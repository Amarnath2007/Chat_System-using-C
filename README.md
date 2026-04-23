# ChatApp — TCP Multi-Client Chat System in C
## For Windows | GCC (MinGW) | Winsock2 + pthreads

---

## Files
| File       | Role                                    |
|------------|-----------------------------------------|
| `server.c` | Multi-client TCP server using select()  |
| `client.c` | TCP client with threaded send/receive   |

---

## Compile Commands

### Server
```
gcc server.c -o server -lws2_32
```

### Client
```
gcc client.c -o client -lws2_32 -lpthread
```

> **Requires MinGW-w64** — download from https://www.mingw-w64.org/
> pthreads is included with MinGW-w64 (winpthreads).

---

## Run Instructions

**Step 1 — Start the server (one terminal):**
```
server.exe
```

**Step 2 — Start one or more clients (separate terminals):**
```
client.exe
```
Enter `127.0.0.1` as IP and `8080` as port when prompted.

---

## Features

| Feature                        | Status |
|-------------------------------|--------|
| TCP socket (AF_INET)          | ✅     |
| Multiple clients via select() | ✅     |
| Username system               | ✅     |
| Broadcast messages            | ✅     |
| Join / leave notifications    | ✅     |
| Private messaging (/pm)       | ✅     |
| /list online users            | ✅     |
| /help command                 | ✅     |
| /quit graceful exit           | ✅     |
| Max 10 clients enforced       | ✅     |
| Duplicate username check      | ✅     |
| Server crash-safe             | ✅     |
| Threaded client I/O           | ✅     |

---

## Sample Session

**Server window:**
```
============================================
  ChatApp Server  |  Port: 8080
  Max Clients: 10
============================================
[SERVER] Chat Server started on port 8080
[SERVER] Waiting for connections...

[SERVER] New connection from 127.0.0.1:54312 (slot 0)
[SERVER] Alice joined the chat. (1 user online)
[Alice]: Hello everyone!
[SERVER] New connection from 127.0.0.1:54318 (slot 1)
[SERVER] Bob joined the chat. (2 users online)
[Bob]: Hey Alice!
[SERVER] Bob disconnected. (1 user online)
```

**Client window (Alice):**
```
============================================
  ChatApp Client  |  Connecting to server
============================================
Server IP   : 127.0.0.1
Server Port : 8080
[CLIENT] Connecting to 127.0.0.1:8080 ...
[CLIENT] Connected!

Enter your username: Alice
[SERVER] Welcome, Alice! Type /help for commands.
--------------------------------------------
  Commands: /list  /pm <user> <msg>  /help  /quit
--------------------------------------------

[SERVER] Bob joined the chat. (2 users online)
[Bob]: Hey Alice!
Hello Bob!
[Alice]: Hello Bob!
/pm Bob This is private
[PM to Bob]: This is private
/list
[SERVER] Online users: Alice, Bob
/quit
[SERVER] Goodbye!
[CLIENT] Chat session ended. Goodbye!
```
