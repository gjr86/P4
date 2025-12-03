#include <stdio.h>
#include <stdlib.h>
#include "play_nim.h"

int main(int argc, char *argv[]) {
    
    int winner = gameLoop(1); // Start the game with player 1
    
    return winner;
}