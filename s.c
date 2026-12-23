#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <ctype.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define HOST "127.0.0.1"
#define PORT 50007
#define MAX_CLIENTS 64
#define BUF_SIZE 4096

typedef struct {
    int fd;
    char addr[INET_ADDRSTRLEN + 16];
    int active;
} ClientSlot;

static ClientSlot clients[MAX_CLIENTS];
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
static int listen_fd = -1;

static int send_all(int fd, const char *data, size_t len) {
    size_t sent_total = 0;
    while (sent_total < len) {
        ssize_t n = send(fd, data + sent_total, len - sent_total, 0);
        if (n <= 0) {
            return -1;
        }
        sent_total += (size_t)n;
    }
    return 0;
}

static void broadcast_msg(const char *msg, int sender_fd) {
    size_t len = strlen(msg);
    char *payload = malloc(len + 2);
    if (!payload) {
        return;
    }
    memcpy(payload, msg, len);
    payload[len] = '\n';
    payload[len + 1] = '\0';

    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!clients[i].active) {
            continue;
        }
        if (sender_fd >= 0 && clients[i].fd == sender_fd) {
            continue;
        }
        if (send_all(clients[i].fd, payload, len + 1) < 0) {
            shutdown(clients[i].fd, SHUT_RDWR);
            close(clients[i].fd);
            clients[i].fd = -1;
            clients[i].active = 0;
        }
    }
    pthread_mutex_unlock(&clients_mutex);

    free(payload);
}

static void trim_crlf_and_spaces(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t') {
        start++;
    }
    if (start > 0) {
        memmove(s, s + start, strlen(s + start) + 1);
    }
}

static int equals_quit(const char *s) {
    const char *target = "QUIT";
    if (strlen(s) != 4) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        if (toupper((unsigned char)s[i]) != target[i]) {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    int slot_idx;
} ThreadArg;

static void *handle_client(void *arg) {
    ThreadArg *targ = (ThreadArg *)arg;
    int idx = targ->slot_idx;
    free(targ);

    pthread_mutex_lock(&clients_mutex);
    int fd = clients[idx].fd;
    char addr_copy[sizeof(clients[idx].addr)];
    snprintf(addr_copy, sizeof(addr_copy), "%s", clients[idx].addr);
    pthread_mutex_unlock(&clients_mutex);

    printf("[+] Connected: %s\n", addr_copy);
    fflush(stdout);

    char join_msg[128];
    snprintf(join_msg, sizeof(join_msg), "[SYSTEM] %s joined the room.", addr_copy);
    broadcast_msg(join_msg, fd);

    char buffer[BUF_SIZE * 2];
    size_t buf_len = 0;
    char chunk[BUF_SIZE];

    while (1) {
        ssize_t n = recv(fd, chunk, sizeof(chunk), 0);
        if (n <= 0) {
            break;
        }
        if (buf_len + (size_t)n >= sizeof(buffer)) {
            buf_len = 0;
        }
        memcpy(buffer + buf_len, chunk, (size_t)n);
        buf_len += (size_t)n;
        buffer[buf_len] = '\0';

        char *nl;
        while ((nl = strchr(buffer, '\n')) != NULL) {
            *nl = '\0';
            char line[BUF_SIZE];
            snprintf(line, sizeof(line), "%s", buffer);

            size_t rest_len = strlen(nl + 1);
            memmove(buffer, nl + 1, rest_len + 1);
            buf_len = rest_len;

            trim_crlf_and_spaces(line);
            if (line[0] == '\0') {
                continue;
            }

            if (equals_quit(line)) {
                const char *bye = "[SYSTEM] Bye.\n";
                send_all(fd, bye, strlen(bye));
                goto cleanup;
            }

            printf("[%s] %s\n", addr_copy, line);
            fflush(stdout);

            char echo_msg[BUF_SIZE + 64];
            snprintf(echo_msg, sizeof(echo_msg), "[ECHO] %s\n", line);
            send_all(fd, echo_msg, strlen(echo_msg));

            char bcast_msg[BUF_SIZE + 128];
            snprintf(bcast_msg, sizeof(bcast_msg), "[%s] %s", addr_copy, line);
            broadcast_msg(bcast_msg, fd);
        }
    }

cleanup:
    pthread_mutex_lock(&clients_mutex);
    if (clients[idx].active && clients[idx].fd == fd) {
        shutdown(fd, SHUT_RDWR);
        close(fd);
        clients[idx].fd = -1;
        clients[idx].active = 0;
    }
    pthread_mutex_unlock(&clients_mutex);

    printf("[-] Disconnected: %s\n", addr_copy);
    fflush(stdout);

    char left_msg[128];
    snprintf(left_msg, sizeof(left_msg), "[SYSTEM] %s left the room.", addr_copy);
    broadcast_msg(left_msg, -1);
    return NULL;
}

static void on_sigint(int sig) {
    (void)sig;
    if (listen_fd >= 0) {
        close(listen_fd);
        listen_fd = -1;
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_sigint);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = -1;
        clients[i].active = 0;
    }

    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    if (inet_pton(AF_INET, HOST, &addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(listen_fd);
        return 1;
    }

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    if (listen(listen_fd, SOMAXCONN) < 0) {
        perror("listen");
        close(listen_fd);
        return 1;
    }

    printf("Server listening on %s:%d (Ctrl+C to stop)\n", HOST, PORT);

    while (listen_fd >= 0) {
        struct sockaddr_in client_addr;
        socklen_t addrlen = sizeof(client_addr);
        int conn_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &addrlen);
        if (conn_fd < 0) {
            break;
        }

        int slot = -1;
        pthread_mutex_lock(&clients_mutex);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (!clients[i].active) {
                slot = i;
                clients[i].fd = conn_fd;
                clients[i].active = 1;
                char ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));
                snprintf(clients[i].addr, sizeof(clients[i].addr), "%s:%d",
                         ip, ntohs(client_addr.sin_port));
                break;
            }
        }
        pthread_mutex_unlock(&clients_mutex);

        if (slot < 0) {
            const char *full = "[SYSTEM] Server full.\n";
            send_all(conn_fd, full, strlen(full));
            close(conn_fd);
            continue;
        }

        ThreadArg *targ = malloc(sizeof(ThreadArg));
        if (!targ) {
            close(conn_fd);
            continue;
        }
        targ->slot_idx = slot;

        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_client, targ) != 0) {
            perror("pthread_create");
            free(targ);
            pthread_mutex_lock(&clients_mutex);
            clients[slot].active = 0;
            clients[slot].fd = -1;
            pthread_mutex_unlock(&clients_mutex);
            close(conn_fd);
            continue;
        }
        pthread_detach(tid);
    }

    printf("\nShutting down server...\n");
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            shutdown(clients[i].fd, SHUT_RDWR);
            close(clients[i].fd);
            clients[i].active = 0;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
    return 0;
}