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
#define BUF_SIZE 4096

static volatile sig_atomic_t stop_flag = 0;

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

static void *recv_loop(void *arg) {
    int sock_fd = *(int *)arg;
    char buffer[BUF_SIZE * 2];
    size_t buf_len = 0;
    char chunk[BUF_SIZE];

    while (!stop_flag) {
        ssize_t n = recv(sock_fd, chunk, sizeof(chunk), 0);
        if (n <= 0) {
            if (!stop_flag) {
                printf("\n[SYSTEM] Server closed the connection.\n");
                fflush(stdout);
                stop_flag = 1;
            }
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
            size_t l = strlen(buffer);
            if (l > 0 && buffer[l - 1] == '\r') {
                buffer[l - 1] = '\0';
            }
            printf("%s\n", buffer);
            fflush(stdout);

            size_t rest_len = strlen(nl + 1);
            memmove(buffer, nl + 1, rest_len + 1);
            buf_len = rest_len;
        }
    }
    return NULL;
}

static int is_quit(const char *line) {
    char copy[BUF_SIZE];
    snprintf(copy, sizeof(copy), "%s", line);
    size_t len = strlen(copy);
    while (len > 0 && (copy[len - 1] == '\n' || copy[len - 1] == '\r' ||
                       copy[len - 1] == ' ' || copy[len - 1] == '\t')) {
        copy[--len] = '\0';
    }
    size_t start = 0;
    while (copy[start] == ' ' || copy[start] == '\t') {
        start++;
    }
    if (strlen(copy + start) != 4) {
        return 0;
    }
    const char *target = "QUIT";
    for (int i = 0; i < 4; i++) {
        if (toupper((unsigned char)copy[start + i]) != target[i]) {
            return 0;
        }
    }
    return 1;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);

    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    if (inet_pton(AF_INET, HOST, &addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(sock_fd);
        return 1;
    }

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return 1;
    }

    printf("Connected to %s:%d. Type messages, or 'QUIT' to exit.\n", HOST, PORT);

    pthread_t reader;
    if (pthread_create(&reader, NULL, recv_loop, &sock_fd) != 0) {
        perror("pthread_create");
        close(sock_fd);
        return 1;
    }

    char line[BUF_SIZE];
    while (!stop_flag && fgets(line, sizeof(line), stdin) != NULL) {
        if (stop_flag) {
            break;
        }
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') {
            line[len - 1] = '\0';
        }
        char payload[BUF_SIZE + 2];
        snprintf(payload, sizeof(payload), "%s\n", line);
        if (send_all(sock_fd, payload, strlen(payload)) < 0) {
            break;
        }
        if (is_quit(line)) {
            stop_flag = 1;
            break;
        }
    }

    stop_flag = 1;
    shutdown(sock_fd, SHUT_RDWR);
    close(sock_fd);
    pthread_join(reader, NULL);
    return 0;
}