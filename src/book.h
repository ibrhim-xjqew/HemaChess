#pragma once
#include "position.h"

extern bool g_own_book;  // UCI option OwnBook
extern bool g_brother_book;  // UCI option BookStyle = Brother: the openings of the author's brother

// Builds the position -> moves table from src/book_data.h (call once at startup).
void init_book();

// A weighted-random repertoire move for this position, or NO_MOVE when out of book.
Move book_move(const Position& pos);
