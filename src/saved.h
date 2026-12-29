// keeps what katago thinks of a position in the game's file
#ifndef MOKU_SAVED_H
#define MOKU_SAVED_H

#include <stdio.h>

#include "analysis.h"
#include "tree.h"

#define MOKU_SAVED "MOKU" // the property it is in

// writes the property for node, which must have an analysis
void moku_saved_write(const moku_node* node, const moku_node* root, FILE* file);

// turns the property of node into its analysis and removes it; one that is damaged or about another position is only
// removed, and one from a newer version stays as it is
void moku_saved_read(moku_tree* t, moku_node* node);

#endif
