#include <stdio.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include <linux/android/binder.h> // הגדרת המבנים הרשמיים של הדרייבר בקרנל

#define BINDER_VM_SIZE (1024 * 1024) // הקצאת 1MB עבור ה-Binder Buffer

// הגדרת קוד הפקודה הבינארי של ה-SurfaceFlinger מתוך קוד המקור של AOSP (ISurfaceComposer.h)
// לדוגמה, קוד עבור SET_TRANSACTION או CREATE_CONNECTION. נשתמש בערך גנרי לצורך ה-PoC האמפירי.
#define SURFACE_FLINGER_TRANSACTION_CODE 1

/**
 * פונקציית עזר המדמה את התנהגות parcel.writeInterfaceToken() של אנדרואיד.
 * מקבלת מחרוזת ASCII, ממירה אותה ל-UTF-16 (char16_t) בתוך ה-Parcel buffer,
 * ומחשבת אוטומטית את ה-Padding הנדרש ליישור הזיכרון ל-4 בתים.
 */
int write_interface_token(uint32_t *parcel, int start_idx, const char *interface_name) {
    int idx = start_idx;
    size_t len = strlen(interface_name);

    // 1. הזרקת אורך המחרוזת (אנדרואיד מצפה למספר התווים כ-uint32_t)
    parcel[idx++] = (uint32_t)len;

    // 2. ביצוע ה-Casting וההעתקה ל-UTF-16 (כל תו תופס 2 בתים בתוך מערך ה-uint32_t)
    uint16_t *utf16_ptr = (uint16_t *)&parcel[idx];
    for (size_t i = 0; i < len; i++) {
        utf16_ptr[i] = (uint16_t)interface_name[i];
    }

    // 3. חישוב כמות ה-Words (בלוקים של 4 בתים) שתפסנו בזיכרון
    int words_used = ((len * 2) + 3) / 4;
    idx += words_used;

    // 4. ווידוא יישור (Padding) - איפוס של הבית/בתים העודפים בסוף ה-Word האחרונה
    int total_bytes_allocated = words_used * 4;
    int actual_utf16_bytes = len * 2;
    if (total_bytes_allocated > actual_utf16_bytes) {
        uint8_t *byte_ptr = (uint8_t *)&parcel[start_idx + 1]; // הצבעה לתחילת המחרוזת בזיכרון
        for (int i = actual_utf16_bytes; i < total_bytes_allocated; i++) {
            byte_ptr[i] = 0; // ניקוי זיכרון זבל לצורך ה-Interface Check
        }
    }

    return idx; // החזרת האינדקס הפנוי הבא במערך ה-Parcel
}

int main() {
    // 1. פתיחת קובץ הדרייבר הייעודי בקרנל
    int binder_fd = open("/dev/binder", O_RDWR | O_CLOEXEC);
    if (binder_fd < 0) {
        perror("[-] Failed to open /dev/binder");
        return -1;
    }

    // 2. ביצוע mmap - מיפוי זיכרון אקטיבי המאפשר העתקה בודדת (Single-Copy)
    void *binder_vm = mmap(NULL, BINDER_VM_SIZE, PROT_READ, MAP_PRIVATE, binder_fd, 0);
    if (binder_vm == MAP_FAILED) {
        perror("[-] mmap failed");
        close(binder_fd);
        return -1;
    }

    printf("[+] Native Binder Channel Initialized. FD: %d, VM: %p\n", binder_fd, binder_vm);

    // 3. הרכבה דינמית של ה-Parcel Payload (המידע הלוגי של אנדרואיד)
    uint32_t parcel_data[256];
    memset(parcel_data, 0, sizeof(parcel_data));
    int p_idx = 0;

    // א) StrictMode Policy Header (בדרך כלל 0 בממשקים נייטיביים)
    parcel_data[p_idx++] = 0;

    // ב) הזרקה וסריאליזציה אוטומטית של ה-Interface Token
    printf("[*] Serializing Interface Token via Helper function...\n");
    p_idx = write_interface_token(parcel_data, p_idx, "android.gui.ISurfaceComposer");

    // ג) הזרקת ה-Payload הייעודי ל-Surface (לצורך הניסוי האמפירי או ה-Malformed Data)
    parcel_data[p_idx++] = 0x12345678; // Dummy Layer Graphic Hook Data
    parcel_data[p_idx++] = 0x00000000;

    size_t parcel_bytes = p_idx * sizeof(uint32_t);

    // 4. אריזת ה-payload לתוך מבנה הטרנזקציה הרשמי של הקרנל (binder_transaction_data)
    struct binder_transaction_data tr;
    memset(&tr, 0, sizeof(tr));

    tr.target.handle = 0; // Handle 0 פונה למיפוי הראשוני או לשירות המערכת המנוהל
    tr.code = SURFACE_FLINGER_TRANSACTION_CODE;
    tr.flags = TF_ACCEPT_FDS; // אנו מצהירים שאנו מוכנים לקבל File Descriptors בחזרה
    tr.data_size = parcel_bytes;
    tr.data.ptr.buffer = (uintptr_t)parcel_data;
    tr.data.ptr.offsets = 0; // אין אובייקטים פנימיים מורכבים (כמו העברת FD) בשלב זה

    // 5. הרכבת ה-Write Buffer הסופי עבור ה-ioctl
    // אנו חייבים להקדים את הטרנזקציה בקוד הפקודה הלינתי של ה-Binder: BC_TRANSACTION
    uint32_t write_buffer[512];
    memset(write_buffer, 0, sizeof(write_buffer));
    write_buffer[0] = BC_TRANSACTION;
    memcpy(&write_buffer[1], &tr, sizeof(tr));

    struct binder_write_read bwr;
    memset(&bwr, 0, sizeof(bwr));

    bwr.write_size = sizeof(uint32_t) + sizeof(tr);
    bwr.write_consumed = 0;
    bwr.write_buffer = (uintptr_t)write_buffer;
    bwr.read_size = 0;
    bwr.read_consumed = 0;
    bwr.read_buffer = 0;

    // 6. שיגור אטומיקלי ישיר אל הקרנל ועקיפת שכבת ה-Framework הלוגית (WMS)
    printf("[*] Dispatching engineered Parcel payload (%zu bytes) to Kernel...\n", parcel_bytes);
    int res = ioctl(binder_fd, BINDER_WRITE_READ, &bwr);

    if (res < 0) {
        perror("[-] ioctl BINDER_WRITE_READ failed");
    } else {
        printf("[+] Transaction completed. Check logcat for subsequent AVC Denials.\n");
    }

    // ניקוי משאבים
    munmap(binder_vm, BINDER_VM_SIZE);
    close(binder_fd);
    return 0;
}
