#include "mini.h"
#include "qb_ipc.h"
#include "qb_time.h"
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
    char dir[] = "/tmp/qbtestXXXXXX";
    CHECK(mkdtemp(dir) != NULL, "temp dir");
    setenv("QB_RUN_DIR", dir, 1);

    qb_server_t *s = qb_server_open("alarm");
    CHECK(s != NULL, "server opens");
    qb_server_t *dup = qb_server_open("alarm");
    CHECK(dup == NULL, "second server with the same live name refused");

    qb_msg_t m, r;
    qb_msg_init(&m, QM_READING);
    m.v[0] = 72;
    m.v[1] = 362;
    CHECK(qb_send("alarm", &m) == 0, "send");
    CHECK(qb_server_recv(s, &r, 500, NULL) == 1 && r.type == QM_READING && r.v[0] == 72 && r.v[1] == 362, "receive");
    CHECK(r.t_ns > 0, "timestamp set by sender");

    uint64_t t0 = qb_now_ms();
    CHECK(qb_server_recv(s, &r, 100, NULL) == 0, "timeout returns 0");
    uint64_t dt = qb_now_ms() - t0;
    CHECK(dt >= 90 && dt < 400, "timeout is about right");

    CHECK(qb_send("nobody", &m) == -1, "send to missing peer fails, does not hang");

    /* garbage and wrong-size datagrams are dropped, not delivered */
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s/alarm.sock", dir);
    /* a connectionless sender needs its own bound name for replies, but not for plain sends */
    sendto(fd, "junk", 4, 0, (struct sockaddr *)&sa, sizeof sa);
    qb_msg_t bad = m;
    bad.magic = 0;
    sendto(fd, &bad, sizeof bad, 0, (struct sockaddr *)&sa, sizeof sa);
    bad = m;
    bad.type = 999;
    sendto(fd, &bad, sizeof bad, 0, (struct sockaddr *)&sa, sizeof sa);
    CHECK(qb_server_recv(s, &r, 100, NULL) == 0, "invalid datagrams never delivered");
    CHECK(qb_server_dropped(s) == 3, "and counted");
    close(fd);
    qb_send("alarm", &m);
    CHECK(qb_server_recv(s, &r, 500, NULL) == 1, "still healthy after garbage");

    /* request and reply across processes */
    pid_t pid = fork();
    if (pid == 0) {
        qb_msg_t q, rep;
        qb_reply_t *rp = NULL;
        int got = qb_server_recv(s, &q, 2000, &rp);
        if (got == 1 && q.type == QM_QUERY && rp) {
            qb_msg_init(&rep, QM_REPLY_ALARM);
            rep.v[0] = 4;
            qb_server_reply(rp, &rep);
            qb_reply_free(rp);
            _exit(0);
        }
        _exit(1);
    }
    qb_msg_init(&m, QM_QUERY);
    CHECK(qb_call("alarm", &m, &r, 2000) == 0 && r.type == QM_REPLY_ALARM && r.v[0] == 4, "call gets the reply");
    int st = 0;
    waitpid(pid, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "server side ran");

    /* nobody answers: call times out and returns */
    t0 = qb_now_ms();
    CHECK(qb_call("alarm", &m, &r, 200) == -1, "call to a silent server times out");
    dt = qb_now_ms() - t0;
    CHECK(dt >= 150 && dt < 600, "call timeout bounded");

    /* a killed server leaves a stale socket file; a new one must be able to take over */
    qb_server_close(s);
    pid = fork();
    if (pid == 0) {
        qb_server_t *k = qb_server_open("victim");
        _exit(k ? 0 : 1);
    }
    waitpid(pid, &st, 0);
    qb_server_t *again = qb_server_open("victim");
    CHECK(again != NULL, "stale socket from a dead process is replaced");
    qb_server_close(again);

    char cmd[128];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd)) {}
    DONE("ipc");
}
