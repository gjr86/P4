#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <pthread.h>
#include "play_nim.h"

#define MAX_NAME 72
#define MAX_MSG 104
#define MAX_WIRE_MSG 128
#define MAX_PLAYERS 100

typedef struct {
    int sock;
    char name[MAX_NAME+1];
    int playerNum; // 1 or 2 (within a game)
    int inGame;
} Player;

typedef struct {
    pid_t pid;
    char name1[MAX_NAME+1];
    char name2[MAX_NAME+1];
    int active;
} ActiveGame;

/* Active games tracked in parent so we can reject duplicate joins */
ActiveGame activeGames[MAX_PLAYERS/2];

/* Find if a player name is already in an active game */
int isPlayerInActiveGames(const char *name) {
    for (int i = 0; i < MAX_PLAYERS/2; i++) {
        if (!activeGames[i].active) continue;
        if (strcmp(activeGames[i].name1, name) == 0) return 1;
        if (strcmp(activeGames[i].name2, name) == 0) return 1;
    }
    return 0;
}

/* Register an active game for a child pid */
void registerActiveGame(pid_t pid, const char *n1, const char *n2) {
    for (int i = 0; i < MAX_PLAYERS/2; i++) {
        if (!activeGames[i].active) {
            activeGames[i].pid = pid;
            strncpy(activeGames[i].name1, n1, MAX_NAME);
            strncpy(activeGames[i].name2, n2, MAX_NAME);
            activeGames[i].active = 1;
            return;
        }
    }
}

/* Unregister a finished game by pid */
void unregisterActiveGame(pid_t pid) {
    for (int i = 0; i < MAX_PLAYERS/2; i++) {
        if (activeGames[i].active && activeGames[i].pid == pid) {
            activeGames[i].active = 0;
            return;
        }
    }
}

/* SIGCHLD handler: reap children and unregister games */
void sigchld_handler(int signum) {
    (void)signum;
    int status;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        unregisterActiveGame(pid);
    }
}

int readMessage(int sock, char *buf, int size) {
    char header[6];
    int n = read(sock, header, 5);
    if (n != 5)
        return -1;

    header[5] = '\0';

    int version, len;
    if (sscanf(header, "%1d|%2d|", &version, &len) != 2)
        return -1;

    if (version != 0)
        return -1;

    if (len <= 0 || len >= size - 5)
        return -1;

    // Read payload
    int total = 0;
    while (total < len) {
        int r = read(sock, buf + 5 + total, len - total);
        if (r <= 0) return -1;
        total += r;
    }

    // Copy header in front
    memcpy(buf, header, 5);
    buf[5 + len] = '\0';

    // Enforce final character must be '|'
    if (buf[5 + len - 1] != '|')
        return -1;

    return 5 + len;
}

/* Handle a single game between two players */
void playGame(Player p1, Player p2) {
    // Send WAIT to both
    write(p1.sock, "0|05|WAIT|", strlen("0|05|WAIT|"));
    write(p2.sock, "0|05|WAIT|", strlen("0|05|WAIT|"));

    // Send NAME messages
    char body[MAX_MSG];
    char msg[MAX_WIRE_MSG];
    int blen = snprintf(body, sizeof(body), "NAME|1|%s|", p1.name);
    sprintf(msg, "0|%02d|%s", blen, body);
    write(p1.sock, msg, strlen(msg));
    write(p2.sock, msg, strlen(msg));

    blen = snprintf(body, sizeof(body), "NAME|2|%s|", p2.name);
    sprintf(msg, "0|%02d|%s", blen, body);
    write(p1.sock, msg, strlen(msg));
    write(p2.sock, msg, strlen(msg));

    // Initialize game
    int *piles = NULL;
    int numPiles = 0;
    start(&piles, &numPiles);

    int current = 0; // 0 for p1, 1 for p2
    Player players[2] = {p1, p2};

    while(!isGameOver(piles, numPiles)) {
        // Send PLAY to current player
        char body[MAX_MSG];
        int blen = sprintf(body, "PLAY|%d|", players[current].playerNum);
        for (int i = 0; i < numPiles; i++) {
            blen += sprintf(body + blen, "%d%s", piles[i], i < numPiles - 1 ? " " : "");
        }
        blen += sprintf(body + blen, "|");
        char msg[MAX_WIRE_MSG];
        sprintf(msg, "0|%02d|%s", blen, body);
        write(players[current].sock, msg, strlen(msg));

        // Receive MOVE from current player
        char buf[MAX_WIRE_MSG];
        int r = readMessage(players[current].sock, buf, MAX_WIRE_MSG);
        if (r <= 0) {
            perror("readMessage");
            fprintf(stderr, "Error reading from player %d\n", players[current].playerNum);
            continue;
        }
        
        int pile = -1, stones = -1;
        if (sscanf(buf, "0|%*2d|MOVE|%d|%d|", &pile, &stones) != 2) {
            // malformed MOVE
            sprintf(msg, "0|16|FAIL|10 Invalid|");
            write(players[current].sock, msg, strlen(msg));
            continue;
        }

        // Apply the move to the game state. Only switch players on success.
        if (move(pile, stones, piles, numPiles) != 0) {
            // invalid move (e.g., wrong pile/too many stones)
            sprintf(msg, "0|25|FAIL|10 Invalid Move|");
            write(players[current].sock, msg, strlen(msg));
            continue;
        }

        // successful move; switch to other player
        current = 1 - current;
    }

    // Game over
    int winner = (current == 0) ? 2 : 1;
    sprintf(msg, "0|18|OVER|%d|%d %d %d %d %d||", winner, piles[0], piles[1], piles[2], piles[3], piles[4]);
    write(p1.sock, msg, strlen(msg));
    write(p2.sock, msg, strlen(msg));

    close(p1.sock);
    close(p2.sock);
    free(piles);
}

/* (previous single-connection handler removed; matchmaking performed in parent accept loop) */

int main(int argc, char *argv[]) {
    if(argc < 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    int listenSock = socket(AF_INET, SOCK_STREAM, 0);

    int opt = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    bind(listenSock, (struct sockaddr*)&addr, sizeof(addr));
    listen(listenSock, 5);
    printf("Waiting for players on port %d...\n", port);

    /* Simple matchmaking: one waiting slot */
    int waitingSock = -1;
    char waitingName[MAX_NAME+1] = {0};

    while (1) {
        int clientSock = accept(listenSock, NULL, NULL);
        if (clientSock < 0) {
            perror("accept");
            continue;
        }

        printf("New connection accepted (sock=%d)\n", clientSock);

        char buf[MAX_WIRE_MSG];
        int r = readMessage(clientSock, buf, sizeof(buf));
        if (r <= 0) {
            close(clientSock);
            continue;
        }

        char name[MAX_NAME+1];
        if (sscanf(buf, "0|%*2d|OPEN|%72[^|]|", name) != 1) {
            char msg[MAX_WIRE_MSG];
            int blen = snprintf(msg, sizeof(msg), "FAIL|10 Invalid|\n");
            char out[MAX_WIRE_MSG];
            int mlen = snprintf(out, sizeof(out), "0|%02d|%s", blen, msg);
            write(clientSock, out, mlen);
            close(clientSock);
            continue;
        }

        /* Reject if name already in an active game */
        if (isPlayerInActiveGames(name)) {
            char msg[MAX_WIRE_MSG];
            int blen = snprintf(msg, sizeof(msg), "FAIL|25 Already Connected|\n");
            char out[MAX_WIRE_MSG];
            int mlen = snprintf(out, sizeof(out), "0|%02d|%s", blen, msg);
            write(clientSock, out, mlen);
            close(clientSock);
            continue;
        }

        if (waitingSock == -1) {
            /* No one waiting: put this player in the waiting slot */
            waitingSock = clientSock;
            strncpy(waitingName, name, MAX_NAME);
            /* Send WAIT */
            char msg[MAX_WIRE_MSG];
            int blen = snprintf(msg, sizeof(msg), "WAIT|\n");
            char out[MAX_WIRE_MSG];
            int mlen = snprintf(out, sizeof(out), "0|%02d|%s", blen, msg);
            write(clientSock, out, mlen);
            continue;
        } else {
            /* Found a partner: create Players and fork a child to run the game */
            Player p1, p2;
            p1.sock = waitingSock;
            strncpy(p1.name, waitingName, MAX_NAME);
            p1.playerNum = 1;
            p1.inGame = 1;

            p2.sock = clientSock;
            strncpy(p2.name, name, MAX_NAME);
            p2.playerNum = 2;
            p2.inGame = 1;

            pid_t pid = fork();
            if (pid < 0) {
                perror("fork");
                close(waitingSock);
                close(clientSock);
                waitingSock = -1;
                waitingName[0] = '\0';
                continue;
            }
            if (pid == 0) {
                /* Child: run the game */
                close(listenSock);
                playGame(p1, p2);
                exit(0);
            } else {
                /* Parent: register active game and close sockets (child owns them) */
                registerActiveGame(pid, p1.name, p2.name);
                close(waitingSock);
                close(clientSock);
                waitingSock = -1;
                waitingName[0] = '\0';
            }
        }
    }

    close(listenSock);
    return 0;
}
