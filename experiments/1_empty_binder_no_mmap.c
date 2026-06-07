#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h> // בשביל פונקציית ioctl

// כולל את הגדרות ה-Structs הרשמיות של הליבה עבור ה-Binder
#include <linux/android/binder.h>

int main() {
    printf("[*] Opening Binder Driver...\n");
    int fd = open("/dev/binder", O_RDWR | O_CLOEXEC);

    if (fd < 0) {
        perror("[-] Error: Could not open binder");
        return -1;
    }
    printf("[+] Binder opened successfully. FD: %d\n", fd);

    // אנחנו מדלגים בכוונה על שלב ה-mmap!

    // הכנת המעטפת (הטופס לפקיד הדואר)
    struct binder_write_read bwr;

    // מאפסים את המבנה כדי שלא יהיה בו זבל מהזיכרון
    // כרגע הגדלים של הכתיבה והקריאה הם 0 (הודעה ריקה)
    bwr.write_size = 0;
    bwr.write_consumed = 0;
    bwr.write_buffer = 0;

    bwr.read_size = 0;
    bwr.read_consumed = 0;
    bwr.read_buffer = 0;

    printf("[*] Attempting ioctl call WITHOUT mmap...\n");

    // קריאת ה-ioctl הרשמית אל הדרייבר
    int result = ioctl(fd, BINDER_WRITE_READ, &bwr);

    if (result < 0) {
        perror("[-] ioctl failed");
    } else {
        printf("[+] Success! ioctl returned: %d\n", result);
    }

    close(fd);
    return 0;
}
