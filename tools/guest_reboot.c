/* Exercise the guest Exec reboot path N times, using a persistent disk counter. */
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

static int read_uint(const char *path, int fallback)
{
    char buf[32];
    int val = 0, any = 0, i;
    BPTR f = Open(path, MODE_OLDFILE);
    if (!f) return fallback;
    LONG n = Read(f, buf, sizeof(buf) - 1);
    Close(f);
    if (n <= 0) return fallback;
    buf[n] = '\0';
    for (i = 0; i < n; i++) {
        if (buf[i] >= '0' && buf[i] <= '9') {
            val = val * 10 + (buf[i] - '0');
            any = 1;
        } else if (any) {
            break;
        }
    }
    return any ? val : fallback;
}

int main(void)
{
    int target = read_uint("SYS:reboot-target.txt", 1);
    int count = read_uint("SYS:reboot-count.txt", 0);
    BPTR file;
    char out[16];
    int n = 0;
    if (count >= target) return 0;
    count++;
    /* Format decimal count without stdio bloat. */
    {
        char tmp[16];
        int t = 0, v = count;
        do { tmp[t++] = (char)('0' + (v % 10)); v /= 10; } while (v > 0);
        while (t > 0) out[n++] = tmp[--t];
        out[n++] = '\n';
        out[n] = '\0';
    }
    file = Open("SYS:reboot-count.txt", MODE_NEWFILE);
    if (!file) return 20;
    Write(file, out, n);
    Close(file);
    Delay(25);
    ColdReboot();
    return 20;
}
