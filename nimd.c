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
} Player;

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
    for(int i=0;i<2;i++) {
        players[i].sock = accept(listenSock, NULL, NULL);
        char buf[MAX_WIRE_MSG];
        readMessage(players[i].sock, buf, MAX_WIRE_MSG);

        char name[MAX_NAME+1];
        sscanf(buf, "0|%*2d|OPEN|%72[^|]|", name);
        strncpy(players[i].name, name, MAX_NAME);
        players[i].playerNum = i+1;

        write(players[i].sock, "0|05|WAIT|\n", strlen("0|05|WAIT|\n"));
        printf("Player %d connected: %s\n", i+1, players[i].name);
    }

    // Send NAME messages
    char msg[MAX_WIRE_MSG];
    sprintf(msg, "0|%zu|NAME|1|%s|\n", sizeof(players[0].name), players[0].name);
    write(players[0].sock, msg, strlen(msg));
    sprintf(msg, "0|%zu|NAME|2|%s|\n", sizeof(players[1].name), players[1].name);
    write(players[1].sock, msg, strlen(msg));

    // Initialize game
    int *piles = NULL;
    int numPiles = 0;
    start(&piles, &numPiles);

    int current = 0; // player index

    /* Send initial PLAY to both players before any moves */
    
        char body[MAX_MSG];
        int blen = sprintf(body, "PLAY|%d|", players[current].playerNum);
        for (int i = 0; i < numPiles; i++) {
            blen += sprintf(body + blen, "%d%s", piles[i], i < numPiles - 1 ? " " : "");
        }
        blen += sprintf(body + blen, "|");
        sprintf(msg, "0|%02d|%s\n", blen, body);
        write(players[0].sock, msg, strlen(msg));
        write(players[1].sock, msg, strlen(msg));
    

    while(!isGameOver(piles, numPiles)) {
        // Receive MOVE from current player
        char buf[MAX_WIRE_MSG];
        int r = readMessage(players[current].sock, buf, MAX_WIRE_MSG);
        if (r <= 0) {
            perror("readMessage");
            fprintf(stderr, "Error reading from player %d (sock=%d)\n", players[current].playerNum, players[current].sock);
            continue;
        }
        printf("Received (%d bytes) from player %d (sock=%d): %s\n", r, players[current].playerNum, players[current].sock, buf);
        int pile = -1, stones = -1;
        if (sscanf(buf, "0|%*2d|MOVE|%d|%d|", &pile, &stones) != 2) {
            // malformed MOVE
            sprintf(msg, "0|18|FAIL|10 Invalid|\n");
            write(players[current].sock, msg, strlen(msg));
            continue;
        }

        // Apply the move to the game state. Only switch players on success.
        if (move(pile, stones, piles, numPiles) != 0) {
            // invalid move (e.g., wrong pile/too many stones)
            sprintf(msg, "0|18|FAIL|10 Invalid Move|\n");
            write(players[current].sock, msg, strlen(msg));
            continue;
        }

        // successful move; switch to other player
        current = 1 - current;

        /* After a successful move, send PLAY once to both players reflecting the new state */
        
            char body[MAX_MSG];
            int blen = sprintf(body, "PLAY|%d|", players[current].playerNum);
            for (int i = 0; i < numPiles; i++) {
                blen += sprintf(body + blen, "%d%s", piles[i], i < numPiles - 1 ? " " : "");
            }
            blen += sprintf(body + blen, "|");
            sprintf(msg, "0|%02d|%s\n", blen, body);
            write(players[0].sock, msg, strlen(msg));
            write(players[1].sock, msg, strlen(msg));
        
    }

    // Game over
    int winner = (current==0)?2:1;
    sprintf(msg, "0|18|OVER|%d|%d %d %d %d %d||\n", winner, piles[0], piles[1], piles[2], piles[3], piles[4]);
    write(players[0].sock, msg, strlen(msg));
    write(players[1].sock, msg, strlen(msg));

    close(players[0].sock);
    close(players[1].sock);
    free(piles);
    return 0;
}