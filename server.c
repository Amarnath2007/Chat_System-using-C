/*
 * ============================================================
 *  ChatApp - Server (server.c)
 *  TCP Multi-Client Chat Server using select()
 * ============================================================
 *
 *  COMPILE : gcc server.c -o server -lws2_32
 *  RUN     : server.exe
 *
 *  SAMPLE OUTPUT:
 *  -------------------------------------------------------
 *  [SERVER] Chat Server started on port 8080
 *  [SERVER] Waiting for connections...
 *  [SERVER] New connection from 127.0.0.1:54312 (slot 0)
 *  [SERVER] Alice joined the chat. (1 user online)
 *  [Alice]: Hello everyone!
 *  [SERVER] Bob joined the chat. (2 users online)
 *  [Bob]: Hey Alice!
 *  [SERVER] Bob disconnected. (1 user online)
 *  -------------------------------------------------------
 */

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#pragma comment(lib, "ws2_32.lib")

/* ── Configuration ──────────────────────────────────────── */
#define PORT            8080
#define MAX_CLIENTS     10
#define BUFFER_SIZE     1024
#define USERNAME_SIZE   32

/* ── Client record ──────────────────────────────────────── */
typedef struct {
    SOCKET fd;
    char   username[USERNAME_SIZE];
    int    active;
    char   ip[INET_ADDRSTRLEN];
} Client;

/* ── Globals ────────────────────────────────────────────── */
static Client clients[MAX_CLIENTS];
static int    client_count = 0;

/* ── Portable case-insensitive string compare ───────────── */
static int str_iequal(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++; b++;
    }
    return (*a == '\0' && *b == '\0');
}

/* ── Safe string copy (always NUL-terminates) ───────────── */
static void safe_strcpy(char *dst, const char *src, size_t dst_size) {
    if (dst_size == 0) return;
    strncpy(dst, src, dst_size - 1);
    dst[dst_size - 1] = '\0';
}

/* ── Safe string concat ─────────────────────────────────── */
static void safe_strcat(char *dst, const char *src, size_t dst_size) {
    size_t used = strlen(dst);
    if (used >= dst_size - 1) return;
    strncat(dst, src, dst_size - used - 1);
}

/* ── Strip trailing CR / LF ─────────────────────────────── */
static void strip_crlf(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len-1] == '\r' || s[len-1] == '\n')) {
        s[--len] = '\0';
    }
}

/* ── Count active clients ────────────────────────────────── */
static int online_count(void) {
    int n = 0;
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].active) n++;
    return n;
}

/* ── Send a string to one socket ────────────────────────── */
static int send_msg(SOCKET fd, const char *msg) {
    int len = (int)strlen(msg);
    return (send(fd, msg, len, 0) == SOCKET_ERROR) ? -1 : 0;
}

/* ── Broadcast to all active clients except exclude_fd ──── */
static void broadcast(const char *msg, SOCKET exclude_fd) {
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].active && clients[i].fd != exclude_fd)
            send_msg(clients[i].fd, msg);
}

/* ── Send a private message; returns 1 if target found ──── */
static int private_msg(const char *from, const char *to, const char *text) {
    char buf[BUFFER_SIZE];
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && str_iequal(clients[i].username, to)) {
            snprintf(buf, sizeof(buf), "[PM from %s]: %s\n", from, text);
            send_msg(clients[i].fd, buf);
            return 1;
        }
    }
    return 0;
}

/* ── Find an empty slot; returns index or -1 ────────────── */
static int find_free_slot(void) {
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (!clients[i].active) return i;
    return -1;
}

/* ── Remove a client cleanly ────────────────────────────── */
static void remove_client(int idx) {
    char notice[BUFFER_SIZE];
    if (!clients[idx].active) return;

    closesocket(clients[idx].fd);
    clients[idx].active = 0;
    client_count--;

    snprintf(notice, sizeof(notice),
             "[SERVER] %s disconnected. (%d user%s online)\n",
             clients[idx].username,
             online_count(),
             online_count() == 1 ? "" : "s");

    printf("%s", notice);
    broadcast(notice, INVALID_SOCKET);
}

/* ── Accept and register a new connection ───────────────── */
static void handle_new_connection(SOCKET server_fd) {
    struct sockaddr_in addr;
    int addrlen = sizeof(addr);
    char buf[BUFFER_SIZE];
    char notice[BUFFER_SIZE];

    SOCKET new_fd = accept(server_fd, (struct sockaddr *)&addr, &addrlen);
    if (new_fd == INVALID_SOCKET) {
        fprintf(stderr, "[ERROR] accept() failed: %d\n", WSAGetLastError());
        return;
    }

    /* inet_ntoa is available in all Winsock versions */
    char ip[INET_ADDRSTRLEN];
    safe_strcpy(ip, inet_ntoa(addr.sin_addr), sizeof(ip));
    int port = ntohs(addr.sin_port);

    int slot = find_free_slot();
    if (slot == -1) {
        send_msg(new_fd, "[SERVER] Sorry, the chat room is full (max 10).\n");
        closesocket(new_fd);
        printf("[SERVER] Rejected %s:%d - room full.\n", ip, port);
        return;
    }

    /* Prompt for username */
    send_msg(new_fd, "Enter your username: ");

    int bytes = recv(new_fd, buf, sizeof(buf) - 1, 0);
    if (bytes <= 0) { closesocket(new_fd); return; }
    buf[bytes] = '\0';
    strip_crlf(buf);

    if (strlen(buf) == 0 || strlen(buf) >= USERNAME_SIZE) {
        send_msg(new_fd, "[SERVER] Invalid username. Disconnecting.\n");
        closesocket(new_fd);
        return;
    }

    /* Reject duplicate username */
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && str_iequal(clients[i].username, buf)) {
            send_msg(new_fd, "[SERVER] Username already taken. Disconnecting.\n");
            closesocket(new_fd);
            return;
        }
    }

    /* Register */
    clients[slot].fd     = new_fd;
    clients[slot].active = 1;
    safe_strcpy(clients[slot].username, buf, sizeof(clients[slot].username));
    safe_strcpy(clients[slot].ip,       ip,  sizeof(clients[slot].ip));
    client_count++;

    printf("[SERVER] New connection from %s:%d (slot %d)\n", ip, port, slot);

    snprintf(notice, sizeof(notice),
             "[SERVER] %s joined the chat. (%d user%s online)\n",
             clients[slot].username,
             online_count(),
             online_count() == 1 ? "" : "s");
    printf("%s", notice);

    char welcome[BUFFER_SIZE];
    snprintf(welcome, sizeof(welcome),
             "[SERVER] Welcome, %s! Type /help for commands.\n",
             clients[slot].username);
    send_msg(new_fd, welcome);

    broadcast(notice, new_fd);
}

/* ── Handle a message from an existing client ───────────── */
static void handle_client_message(int idx) {
    char raw[BUFFER_SIZE];
    char out[BUFFER_SIZE];

    int bytes = recv(clients[idx].fd, raw, sizeof(raw) - 1, 0);
    if (bytes <= 0) {
        remove_client(idx);
        return;
    }
    raw[bytes] = '\0';
    strip_crlf(raw);

    if (strlen(raw) == 0) return;

    /* /quit */
    if (str_iequal(raw, "/quit")) {
        send_msg(clients[idx].fd, "[SERVER] Goodbye!\n");
        remove_client(idx);
        return;
    }

    /* /list */
    if (str_iequal(raw, "/list")) {
        char list_buf[BUFFER_SIZE];
        safe_strcpy(list_buf, "[SERVER] Online users: ", sizeof(list_buf));
        int first = 1;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].active) {
                if (!first) safe_strcat(list_buf, ", ", sizeof(list_buf));
                safe_strcat(list_buf, clients[i].username, sizeof(list_buf));
                first = 0;
            }
        }
        safe_strcat(list_buf, "\n", sizeof(list_buf));
        send_msg(clients[idx].fd, list_buf);
        return;
    }

    /* /help */
    if (str_iequal(raw, "/help")) {
        const char *help =
            "--------- Commands ---------\n"
            " /list              - Show online users\n"
            " /pm <user> <msg>   - Private message\n"
            " /quit              - Leave the chat\n"
            " /help              - Show this menu\n"
            "----------------------------\n";
        send_msg(clients[idx].fd, help);
        return;
    }

    /* /pm <username> <message> — manual parsing, no sscanf_s */
    if (strncmp(raw, "/pm ", 4) == 0) {
        char *rest = raw + 4;
        char  target[USERNAME_SIZE];
        char  pmtext[BUFFER_SIZE];

        /* First word = target username */
        int i = 0;
        while (rest[i] && rest[i] != ' ' && i < USERNAME_SIZE - 1) {
            target[i] = rest[i];
            i++;
        }
        target[i] = '\0';

        if (target[0] == '\0' || rest[i] != ' ' || rest[i+1] == '\0') {
            send_msg(clients[idx].fd,
                     "[SERVER] Usage: /pm <username> <message>\n");
            return;
        }

        safe_strcpy(pmtext, rest + i + 1, sizeof(pmtext));

        if (private_msg(clients[idx].username, target, pmtext)) {
            char ack[BUFFER_SIZE];
            snprintf(ack, sizeof(ack), "[PM to %s]: %s\n", target, pmtext);
            send_msg(clients[idx].fd, ack);
        } else {
            char err[BUFFER_SIZE];
            snprintf(err, sizeof(err),
                     "[SERVER] User '%s' not found.\n", target);
            send_msg(clients[idx].fd, err);
        }
        return;
    }

    /* Regular broadcast */
    snprintf(out, sizeof(out), "[%s]: %s\n", clients[idx].username, raw);
    printf("%s", out);
    broadcast(out, clients[idx].fd);
}

/* ── main ───────────────────────────────────────────────── */
int main(void) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[ERROR] WSAStartup failed.\n");
        return 1;
    }

    memset(clients, 0, sizeof(clients));

    SOCKET server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) {
        fprintf(stderr, "[ERROR] socket() failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
               (const char *)&opt, sizeof(opt));

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port        = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr,
             sizeof(server_addr)) == SOCKET_ERROR) {
        fprintf(stderr, "[ERROR] bind() failed: %d\n", WSAGetLastError());
        closesocket(server_fd);
        WSACleanup();
        return 1;
    }

    if (listen(server_fd, 5) == SOCKET_ERROR) {
        fprintf(stderr, "[ERROR] listen() failed: %d\n", WSAGetLastError());
        closesocket(server_fd);
        WSACleanup();
        return 1;
    }

    printf("============================================\n");
    printf("  ChatApp Server  |  Port: %d\n", PORT);
    printf("  Max Clients    : %d\n", MAX_CLIENTS);
    printf("============================================\n");
    printf("[SERVER] Chat Server started on port %d\n", PORT);
    printf("[SERVER] Waiting for connections...\n\n");

    /* ── select() event loop ── */
    while (1) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);

        SOCKET max_fd = server_fd;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].active) {
                FD_SET(clients[i].fd, &read_fds);
                if (clients[i].fd > max_fd)
                    max_fd = clients[i].fd;
            }
        }

        int activity = select(0, &read_fds, NULL, NULL, NULL);
        if (activity == SOCKET_ERROR) {
            fprintf(stderr, "[ERROR] select() failed: %d\n",
                    WSAGetLastError());
            break;
        }

        if (FD_ISSET(server_fd, &read_fds))
            handle_new_connection(server_fd);

        for (int i = 0; i < MAX_CLIENTS; i++)
            if (clients[i].active && FD_ISSET(clients[i].fd, &read_fds))
                handle_client_message(i);
    }

    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].active) closesocket(clients[i].fd);
    closesocket(server_fd);
    WSACleanup();
    return 0;
}
