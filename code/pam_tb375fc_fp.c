/*
 * pam_tb375fc_fp - fingerprint authentication for TB375FC (Lenovo Pad Pro 12.7)
 * via /usr/local/bin/tb375fc-fp-auth (chroot + vendor Goodix HAL + TEE).
 *
 * module args: timeout=<seconds to wait for a touch>
 * Returns PAM_SUCCESS on a match, PAM_IGNORE otherwise so the password stack
 * still works.
 */
#include <security/pam_modules.h>
#include <security/pam_ext.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <signal.h>
#include <time.h>

static int run_helper(int secs) {
    pid_t pid;
    time_t start;
    int status;
    char secbuf[16];
    snprintf(secbuf, sizeof secbuf, "%d", secs);
    pid = fork();
    if (pid < 0) return PAM_IGNORE;
    if (pid == 0) {
        execl("/usr/local/bin/tb375fc-fp-auth", "tb375fc-fp-auth", secbuf, (char *)0);
        _exit(127);
    }
    start = time(0);
    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) break;
        if (r < 0) return PAM_IGNORE;
        if (time(0) - start > secs + 20) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            return PAM_IGNORE;
        }
        usleep(100000);
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return PAM_SUCCESS;
    return PAM_IGNORE;
}

PAM_EXTERN int pam_sm_authenticate(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    int secs = 8, i;
    const void *tok = NULL;
    (void)flags;
    for (i = 0; i < argc; i++) {
        if (strncmp(argv[i], "timeout=", 8) == 0) secs = atoi(argv[i] + 8);
    }
    /* If the application already supplied a non-empty password, don't block
       the password path: fall through immediately. */
    if (pam_get_item(pamh, PAM_AUTHTOK, &tok) == PAM_SUCCESS && tok && ((const char *)tok)[0]) {
        return PAM_IGNORE;
    }
    pam_info(pamh, "Place your finger on the fingerprint sensor");
    return run_helper(secs);
}

PAM_EXTERN int pam_sm_setcred(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    (void)pamh; (void)flags; (void)argc; (void)argv;
    return PAM_SUCCESS;
}
