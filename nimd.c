#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include "play_nim.h"

#define MAX_NAME 72
#define MAX_MSG 104
#define MAX_WIRE_MSG 128

typedef struct {
    int sock;
    char name[MAX_NAME+1];
    int playerNum; // 1 or 2
    int inGame; // Handled as Boolean (0 or !0)
} Player;

// Returns 1 if the player has already opened (name is non-empty), 0 otherwise
int hasAlreadyOpened(Player *player) {
    return player->name[0] != '\0';
}

int readMessage(int sock, char *buf, int size) {
    char header[6];
    
    // Read the 5-byte header
    int n = read(sock, header, 5);
    if (n != 5) {
        // Malformed header: return FAIL message immediately
        snprintf(buf, size, "0|16|FAIL|10 INVALID|");
        return strlen(buf);
    }

    header[5] = '\0';

    int version, len;
    // Parse version and length
    if (sscanf(header, "%1d|%2d|", &version, &len) != 2) {
        snprintf(buf, size, "0|16|FAIL|10 INVALID|");
        return strlen(buf);
    }

    // Check protocol version
    if (version != 0) {
        snprintf(buf, size, "0|16|FAIL|10 INVALID|");
        return strlen(buf);
    }

    // Check length bounds
    if (len <= 0 || len >= size - 5) {
        snprintf(buf, size, "0|16|FAIL|10 INVALID|");
        return strlen(buf);
    }

    // Read payload
    int total = 0;
    while (total < len) {
        int r = read(sock, buf + 5 + total, len - total);
        if (r <= 0) {
            // Error or EOF during payload read
            snprintf(buf, size, "0|16|FAIL|10 INVALID|");
            return strlen(buf);
        }
        total += r;
    }

    // Copy header in front
    memcpy(buf, header, 5);
    buf[5 + len] = '\0';

    // Enforce final character must be '|'
    if (buf[5 + len - 1] != '|') {
        snprintf(buf, size, "0|16|FAIL|10 INVALID|");
        return strlen(buf);
    }

    printf("readMessage OK (%d bytes): \"%s\"\n", 5 + len, buf);
    return 5 + len;
}

int main(int argc, char *argv[]) {
    if(argc < 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    int listenSock = socket(AF_INET, SOCK_STREAM, 0);

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    bind(listenSock, (struct sockaddr*)&addr, sizeof(addr));
    listen(listenSock, 5);
    printf("Waiting for players on port %d...\n", port);

    Player players[2];
    for (int i = 0; i < 2; i++) {
        players[i].sock = accept(listenSock, NULL, NULL);
        char buf[MAX_WIRE_MSG];
        char msg[MAX_WIRE_MSG];  // <-- define msg here
        readMessage(players[i].sock, buf, MAX_WIRE_MSG);

        // If the client sent MOVE before finishing OPEN
        if (strncmp(buf + 5, "MOVE|", 5) == 0) {
            snprintf(msg, sizeof(msg), "0|20|FAIL|24 Not Playing|");
            write(players[i].sock, msg, strlen(msg));
            close(players[i].sock);
            i--; // retry this slot
            continue;
        }

        // Check if the player already sent OPEN
        if (hasAlreadyOpened(&players[i])) {
            snprintf(msg, sizeof(msg), "0|21|FAIL|23 Already Open|");
            write(players[i].sock, msg, strlen(msg));
            close(players[i].sock);
            i--; // retry this slot
            continue;
        }
        
        // Must start with OPEN|
        if (strncmp(buf + 5, "OPEN|", 5) != 0) {
            snprintf(msg, sizeof(msg), "0|16|FAIL|10 Invalid|");
            write(players[i].sock, msg, strlen(msg));
            close(players[i].sock);
            i--; // retry this slot
            continue;
        }

        // Extract name
        char name[MAX_NAME+1];
        if (sscanf(buf, "0|%*2d|OPEN|%72[^|]|", name) != 1) {
            snprintf(msg, sizeof(msg), "0|16|FAIL|10 Invalid|");
            write(players[i].sock, msg, strlen(msg));
            close(players[i].sock);
            i--;
            continue;
        }

        // Check for empty name
        if (strlen(name) == 0) {
            snprintf(msg, sizeof(msg), "0|16|FAIL|10 Invalid|");
            write(players[i].sock, msg, strlen(msg));
            close(players[i].sock);
            i--;
            continue;
        }

        // Check name length
        if (strlen(name) > MAX_NAME) {
            snprintf(msg, sizeof(msg), "0|18|FAIL|21 Long Name|");
            write(players[i].sock, msg, strlen(msg));
            close(players[i].sock);
            i--;
            continue;
        }

        // Check if name already in use
        for (int j = 0; j < i; j++) {
            if (strcmp(name, players[j].name) == 0) {
                snprintf(msg, sizeof(msg), "0|24|FAIL|22 Already Playing|");
                write(players[i].sock, msg, strlen(msg));
                close(players[i].sock);
                i--;
                continue;
            }
        }

        strncpy(players[i].name, name, MAX_NAME);
        players[i].playerNum = i + 1;

        // Send WAIT
        write(players[i].sock, "0|05|WAIT|", strlen("0|05|WAIT|"));
        printf("Player %d connected: %s\n", i+1, players[i].name);
    }

    // Send NAME messages
    char body[MAX_MSG];
    char msg[MAX_WIRE_MSG];
    int blen = snprintf(body, sizeof(body), "NAME|%d|%s|", 1, players[0].name);
    sprintf(msg, "0|%02d|%s", blen, body);
    write(players[0].sock, msg, strlen(msg));
    players[0].inGame = 1;
    blen = snprintf(body, sizeof(body), "NAME|%d|%s|", 2, players[1].name);
    sprintf(msg, "0|%02d|%s", blen, body);    
    write(players[1].sock, msg, strlen(msg));
    players[1].inGame = 1;

    // Initialize game
    int *piles = NULL;
    int numPiles = 0;
    start(&piles, &numPiles);

    int current = 0; // index of current player (0 or 1)

    while (!isGameOver(piles, numPiles)) {
        char body[MAX_MSG];
        char msg[MAX_WIRE_MSG];

        // Construct PLAY body
        int body_len = snprintf(body, sizeof(body), "PLAY|%d|", players[current].playerNum);
        for (int i = 0; i < numPiles; i++) {
            body_len += snprintf(body + body_len, sizeof(body) - body_len, "%d%s",
                                piles[i], i < numPiles - 1 ? " " : "");
        }
        body_len += snprintf(body + body_len, sizeof(body) - body_len, "|");

        // Construct full wire message
        int msg_len = snprintf(msg, sizeof(msg), "0|%02d|%s", body_len, body);

        // Send exact length only
        write(players[current].sock, msg, msg_len);

        // Receive MOVE from current player
        char buf[MAX_WIRE_MSG];
        int r = readMessage(players[current].sock, buf, sizeof(buf));
        if (r <= 0) {
            perror("readMessage");
            fprintf(stderr, "Error reading from player %d (sock=%d)\n", players[current].playerNum, players[current].sock);
            continue;
        }

        int pile = -1, stones = -1;
        printf(" --- %i --- ", sscanf(buf, "0|%*2d|MOVE|%d|%d|", &pile, &stones));
        if (sscanf(buf, "0|%*2d|MOVE|%d|%d|", &pile, &stones) != 2) {
            // Malformed MOVE
            printf("\n");
            snprintf(msg, sizeof(msg), "0|16|FAIL|10 Invalid|");
            write(players[current].sock, msg, strlen(msg));
            continue;
        }

        // Validate move
        if (pile < 1 || pile > numPiles || stones < 1 || stones > piles[pile]) {
            snprintf(msg, sizeof(msg), "0|26|FAIL|32 Pile Index|\n");
            write(players[current].sock, msg, strlen(msg));
            continue;
        }

        // Apply the move
        move(pile, stones, piles, numPiles);

        // Switch to the other player
        current = 1 - current;
    }
    // Game over: current player just played, so winner is current + 1
    int winner = current;

    snprintf(msg, sizeof(msg), "0|18|OVER|%d|", winner);
    int len = strlen(msg);
    for (int i = 0; i < numPiles; i++) {
        len += snprintf(msg + len, sizeof(msg) - len, "%d%s", piles[i], i < numPiles - 1 ? " " : "");
    }
    snprintf(msg + len, sizeof(msg) - len, "|");

    // Send game-over to both players
    write(players[0].sock, msg, strlen(msg));
    write(players[1].sock, msg, strlen(msg));

    close(players[0].sock);
    close(players[1].sock);
    free(piles);
    return 0;
}