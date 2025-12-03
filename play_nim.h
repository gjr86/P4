/*
 * play_nim.h
 */

#ifndef PLAY_NIM_H
#define PLAY_NIM_H

/*
 * Initialize the piles for a new game.
 * Allocates an array of ints and assigns it to *piles (caller will own it).
 * On success sets *numPiles and returns 0; on failure returns -1.
 */
int start(int **piles, int *numPiles);

/*
 * Gets a pile number and number of stones to remove
 * Returns 0 on success or -1 for invalid input/move.
 */
int move(int pile, int stones, int *piles, int numPiles);

/*
 * Return 1 if all piles are empty (game over), 0 otherwise.
 */
int isGameOver(int *piles, int numPiles);


/*
 * Main game loop for playing Nim.
 * Takes the starting player (1 or 2) as argument.
 * Returns the winning player number.
 */
int gameLoop(int player);

#endif /* PLAY_NIM_H */