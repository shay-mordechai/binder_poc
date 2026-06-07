#include <stdio.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/android/binder.h> // הגדרת המבנים של הדרייבר

#define BINDER_VM_SIZE (1024 * 1024) // הקצאת 1MB עבור ה-Binder Buffer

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

    // 3. הכנת ה-Payload והרכבת מבנה binder_write_read
    struct binder_write_read bwr;
    unsigned char parcel_buffer[1024]; // כאן נארז ידנית את הנתונים (Byte-by-Byte)

    // סימולציה של אריזת בקשה ללא Window Token (פנייה ישירה ל-SurfaceFlinger)
    bwr.write_size = sizeof(parcel_buffer);
    bwr.write_consumed = 0;
    bwr.write_buffer = (unsigned long)parcel_buffer;
    bwr.read_size = 0;
    bwr.read_consumed = 0;
    bwr.read_buffer = 0;

    // 4. שיגור ישיר אל הקרנל ועקיפת שכבת ה-Framework הלוגית
    // אנו משתמשים בפקודה BINDER_WRITE_READ כדי להעביר את המסר
    int res = ioctl(binder_fd, BINDER_WRITE_READ, &bwr);

    // ניקוי משאבים
    munmap(binder_vm, BINDER_VM_SIZE);
    close(binder_fd);
    return 0;
}
