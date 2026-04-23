/*
 * ============================================================
 *  ChatApp - Client (client.c)
 *  TCP Chat Client with threaded send / receive
 * ============================================================
 *
 *  COMPILE : gcc client.c -o client -lws2_32
 *  RUN     : client.exe
 *
 *  NOTE: Uses Windows CreateThread — no -lpthread needed.
 *
 *  SAMPLE OUTPUT:
 *  -------------------------------------------------------
 *  ============================================
 *    ChatApp Client  |  Connecting to server
 *  ============================================
 *  Server IP   : 127.0.0.1
 *  Server Port : 8080
 *  [CLIENT] Connecting to 127.0.0.1:8080 ...
 *  [CLIENT] Connected!
 *
 *  Enter your username: Alice
 *  [SERVER] Welcome, Alice! Type /help for commands.
 *  --------------------------------------------
 *    Commands: /list  /pm <user> <msg>  /help  /quit
 *  --------------------------------------------
 *
 *  [SERVER] Bob joined the chat. (2 users online)
 *  [Bob]: Hey Alice!
 *  Hello Bob!
 *  [Alice]: Hello Bob!
 *  /pm Bob This is private
 *  [PM to Bob]: This is private
 *  /list
 *  [SERVER] Online users: Alice, Bob
 *  /quit
 *  [SERVER] Goodbye!
 *  [CLIENT] Disconnected from server.
 *  [CLIENT] Chat session ended. Goodbye!
 *  -------------------------------------------------------
 */

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "ws2_32.lib")

/* ── Configuration ──────────────────────────────────────── */
#define BUFFER_SIZE     1024
#define IP_SIZE         64
#define USERNAME_SIZE   32

/* ── Shared state ───────────────────────────────────────── */
static SOCKET         sock    = INVALID_SOCKET;
static volatile int   running = 1;
static HANDLE         console_mutex;

/* ── Safe string copy ───────────────────────────────────── */
static void safe_strcpy(char *dst, const char *src, size_t dst_size) {
    if (dst_size == 0) return;
    strncpy(dst, src, dst_size - 1);
    dst[dst_size - 1] = '\0';
}

/* ── Strip trailing CR / LF ─────────────────────────────── */
static void strip_crlf(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len-1] == '\r' || s[len-1] == '\n'))
        s[--len] = '\0';
}

/* ── Thread-safe console print ──────────────────────────── */
static void safe_print(const char *msg) {
    WaitForSingleObject(console_mutex, INFINITE);
    printf("%s", msg);
    fflush(stdout);
    ReleaseMutex(console_mutex);
}

/* ── Receive thread ─────────────────────────────────────── */
/*
 * Runs in the background, blocking on recv().
 * Prints every message that arrives from the server.
 */
static DWORD WINAPI receive_thread(LPVOID arg) {
    (void)arg;
    char buf[BUFFER_SIZE];

    while (running) {
        int bytes = recv(sock, buf, sizeof(buf) - 1, 0);
        if (bytes <= 0) {
            if (running) {
                safe_print("\n[CLIENT] Disconnected from server.\n");
            }
            running = 0;
            break;
        }
        buf[bytes] = '\0';

        WaitForSingleObject(console_mutex, INFINITE);
        /* Overwrite the current input line so output looks clean */
        printf("\r                                                  \r");
        printf("%s", buf);
        fflush(stdout);
        ReleaseMutex(console_mutex);
    }

    return 0;
}

/* ── Send loop (runs on main thread) ────────────────────── */
static void send_loop(void) {
    char input[BUFFER_SIZE];

    while (running) {
        if (fgets(input, sizeof(input), stdin) == NULL) {
            running = 0;
            break;
        }

        strip_crlf(input);
        if (strlen(input) == 0) continue;

        if (send(sock, input, (int)strlen(input), 0) == SOCKET_ERROR) {
            safe_print("[CLIENT] Failed to send message.\n");
            running = 0;
            break;
        }

        if (_stricmp(input, "/quit") == 0) {
            running = 0;
            break;
        }
    }
}

/* ── Prompt for server IP and port ──────────────────────── */
static void get_server_info(char *ip_out, int *port_out) {
    char tmp[64];

    printf("Server IP   : ");
    fflush(stdout);
    if (fgets(ip_out, IP_SIZE, stdin)) {
        strip_crlf(ip_out);
        if (strlen(ip_out) == 0)
            safe_strcpy(ip_out, "127.0.0.1", IP_SIZE);
    } else {
        safe_strcpy(ip_out, "127.0.0.1", IP_SIZE);
    }

    printf("Server Port : ");
    fflush(stdout);
    if (fgets(tmp, sizeof(tmp), stdin)) {
        *port_out = atoi(tmp);
        if (*port_out <= 0 || *port_out > 65535)
            *port_out = 8080;
    } else {
        *port_out = 8080;
    }
}

/* ── main ───────────────────────────────────────────────── */
int main(void) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[ERROR] WSAStartup failed.\n");
        return 1;
    }

    console_mutex = CreateMutex(NULL, FALSE, NULL);
    if (!console_mutex) {
        fprintf(stderr, "[ERROR] CreateMutex failed.\n");
        WSACleanup();
        return 1;
    }

    printf("============================================\n");
    printf("  ChatApp Client  |  Connecting to server\n");
    printf("============================================\n");

    char server_ip[IP_SIZE];
    int  server_port;
    get_server_info(server_ip, &server_port);

    /* Create TCP socket */
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET) {
        fprintf(stderr, "[ERROR] socket() failed: %d\n", WSAGetLastError());
        CloseHandle(console_mutex);
        WSACleanup();
        return 1;
    }

    /* Build server address using inet_addr (works on all MinGW versions) */
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_port        = htons((u_short)server_port);
    server_addr.sin_addr.s_addr = inet_addr(server_ip);

    if (server_addr.sin_addr.s_addr == INADDR_NONE) {
        fprintf(stderr, "[ERROR] Invalid IP address: %s\n", server_ip);
        closesocket(sock);
        CloseHandle(console_mutex);
        WSACleanup();
        return 1;
    }

    /* Connect to server */
    printf("[CLIENT] Connecting to %s:%d ...\n", server_ip, server_port);
    if (connect(sock, (struct sockaddr *)&server_addr,
                sizeof(server_addr)) == SOCKET_ERROR) {
        fprintf(stderr,
                "[ERROR] connect() failed: %d\n"
                "        Make sure the server is running.\n",
                WSAGetLastError());
        closesocket(sock);
        CloseHandle(console_mutex);
        WSACleanup();
        return 1;
    }
    printf("[CLIENT] Connected!\n\n");

    /*
     * Server sends "Enter your username: " immediately after connect.
     * Receive and display it, then send the user's typed username.
     */
    char prompt[BUFFER_SIZE];
    int  bytes = recv(sock, prompt, sizeof(prompt) - 1, 0);
    if (bytes > 0) {
        prompt[bytes] = '\0';
        printf("%s", prompt);
        fflush(stdout);
    }

    char username[USERNAME_SIZE];
    if (fgets(username, sizeof(username), stdin) == NULL) {
        closesocket(sock);
        CloseHandle(console_mutex);
        WSACleanup();
        return 1;
    }
    strip_crlf(username);
    send(sock, username, (int)strlen(username), 0);

    /* Start receive thread */
    HANDLE recv_tid = CreateThread(NULL, 0, receive_thread, NULL, 0, NULL);
    if (!recv_tid) {
        fprintf(stderr, "[ERROR] CreateThread failed: %lu\n",
                GetLastError());
        closesocket(sock);
        CloseHandle(console_mutex);
        WSACleanup();
        return 1;
    }

    printf("--------------------------------------------\n");
    printf("  Commands: /list  /pm <user> <msg>  /help  /quit\n");
    printf("--------------------------------------------\n\n");

    /* Main thread: read from stdin and send */
    send_loop();

    /* Signal done and wait for receive thread */
    running = 0;
    WaitForSingleObject(recv_tid, 2000);
    CloseHandle(recv_tid);

    closesocket(sock);
    CloseHandle(console_mutex);
    WSACleanup();

    printf("[CLIENT] Chat session ended. Goodbye!\n");
    return 0;
}
