#ifndef QB_IPC_H
#define QB_IPC_H
#include "qb_msg.h"

/*
 * Message passing between the processes. Two backends behind one interface:
 *   ipc_posix.c  Unix datagram sockets. Used for tests on a PC; also builds on QNX.
 *   ipc_qnx.c    QNX native: name_attach / MsgReceive / MsgSend. Build with -DQB_IPC_QNX.
 * Processes are addressed by a short name such as "alarm".
 */
typedef struct qb_server qb_server_t;
typedef struct qb_reply qb_reply_t; /* where to answer one particular request */

/* Creates the endpoint called name. Returns NULL on error (errno set). */
qb_server_t *qb_server_open(const char *name);
void qb_server_close(qb_server_t *s);

/* Waits up to timeout_ms for one valid message. Returns 1 if one arrived (reply may be used
   once with qb_server_reply, or ignored), 0 on timeout, -1 on error. Malformed input is
   dropped silently and counted. */
int qb_server_recv(qb_server_t *s, qb_msg_t *out, int timeout_ms, qb_reply_t **reply);
int qb_server_reply(qb_reply_t *r, const qb_msg_t *msg);
void qb_reply_free(qb_reply_t *r);
unsigned long qb_server_dropped(const qb_server_t *s);

/* Fire and forget. Returns 0 if handed over, -1 if the peer is not there. */
int qb_send(const char *name, const qb_msg_t *msg);
/* Send and wait for the reply. Returns 0 on success, -1 on error or timeout. */
int qb_call(const char *name, const qb_msg_t *req, qb_msg_t *rep, int timeout_ms);

#endif
