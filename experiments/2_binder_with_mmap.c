#include <stdio.h>
#include <fcntl.h>   // בשביל open
#include <unistd.h>  // בשביל close
#include <sys/mman.h> // בשביל mmap ו-munmap

// הגדרת גודל מרחב הזיכרון הווירטואלי של הבינדר (באנדרואיד הסטנדרט לאפליקציה הוא כ-1MB ומטה)
#define BINDER_VM_SIZE (1024 * 1024)

int main() {
    printf("[*] Opening Binder Driver...\n");
    int fd = open("/dev/binder", O_RDWR | O_CLOEXEC);

    if (fd < 0) {
        perror("[-] Error: Could not open binder");
        return -1;
    }
    printf("[+] Binder opened successfully. FD: %d\n", fd);

    // השלב החדש: מיפוי זיכרון וירטואלי מול הדרייבר בקרנל
    // אנחנו מבקשים מהקרנל: "מפה לי אזור זיכרון לקריאה בלבד מהצד שלי (PROT_READ) שהינו פרטי (MAP_PRIVATE)"
    void* binder_watermark = mmap(NULL, BINDER_VM_SIZE, PROT_READ, MAP_PRIVATE, fd, 0);

    if (binder_watermark == MAP_FAILED) {
        perror("[-] Error: mmap failed");
        close(fd);
        return -1;
    }
    printf("[+] mmap allocated successfully at address: %p\n", binder_watermark);

    // ניקוי המשאבים בצורה מסודרת לפני היציאה
    munmap(binder_watermark, BINDER_VM_SIZE); // שחרור הזיכרון הווירטואלי
    close(fd);                               // סגירת הדרייבר בקרנל

    printf("[*] Investigation channel closed safely.\n");
    return 0;
}
