#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include "play_nim.h"

int start(int **piles, int *numPiles) {
    *piles = (int *)malloc(5 * sizeof(int));
    if (*piles == NULL) { // malloc failed
        return -1;
    }
    
    (*piles)[0] = 1;
    (*piles)[1] = 3;
    (*piles)[2] = 5;
    (*piles)[3] = 7;
    (*piles)[4] = 9;
    *numPiles = 5;
    return 0;
}

int move(int pile, int stones, int *piles, int numPiles) {
    if(pile <= 0 || pile > numPiles) { // pile doesnt exist
        return -1;
    }
    pile--;
    if(piles[pile] < stones || stones <= 0) { // removing more stones than exist
        return -1;
    }
    piles[pile] -= stones;
    return 0;
}

int isGameOver(int *piles, int numPiles) {
    for (int i = 0; i < numPiles; i++) {
        if (piles[i] > 0) {
            return 0;
        }
    }
    return 1;
}

int gameLoop(int player) {
    int *piles = NULL;
    int numPiles = 0;
    if (start(&piles, &numPiles) == -1) {
        fprintf(stderr, "Failed to start the game.\n");
        return -1; // Indicate error
    }

    while (!isGameOver(piles, numPiles)) {
        int pile, stones;
        printf("Current piles: ");
        for (int i = 0; i < numPiles; i++) {
            printf("%d ", piles[i]);
        }
        printf("\n");
        printf("Player %d's turn. Enter pile number and stones to remove: ", player);
        if (scanf("%d %d", &pile, &stones) != 2 || move(pile, stones, piles, numPiles) == -1) {
            printf("Invalid move. Try again.\n");
            continue;
        }
        player = (player == 1) ? 2 : 1; // Switch players
    }

    free(piles);
    return (player == 1) ? 2 : 1; // Return winning player
}