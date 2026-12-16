#pragma once
#include <cstdint>

using Bitboard = uint64_t;
using Key = uint64_t;

enum Color : int { WHITE, BLACK };
constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : int { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_PIECE_TYPE };

enum Piece : int {
    W_PAWN, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
    B_PAWN, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING,
    NO_PIECE
};
constexpr Piece make_piece(Color c, PieceType pt) { return Piece(c * 6 + pt); }
constexpr PieceType type_of(Piece p) { return PieceType(p % 6); }
constexpr Color color_of(Piece p) { return Color(p / 6); }

// a1 = 0, b1 = 1, ..., h8 = 63
enum Square : int {
    A1, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    NO_SQ
};
constexpr int file_of(int s) { return s & 7; }
constexpr int rank_of(int s) { return s >> 3; }

enum Castling : int { WK = 1, WQ = 2, BK = 4, BQ = 8 };

// Move: bits 0-5 from, 6-11 to, 12-15 flags.
using Move = uint16_t;
constexpr Move NO_MOVE = 0;

enum MoveFlag : int {
    QUIET = 0, DOUBLE_PUSH = 1, KING_CASTLE = 2, QUEEN_CASTLE = 3,
    CAPTURE = 4, EP_CAPTURE = 5,
    PROMO = 8,          // + 0..3 = N, B, R, Q
    PROMO_CAPTURE = 12  // + 0..3
};

constexpr Move make_move(int from, int to, int flag = QUIET) {
    return Move(from | (to << 6) | (flag << 12));
}
constexpr int from_sq(Move m) { return m & 63; }
constexpr int to_sq(Move m) { return (m >> 6) & 63; }
constexpr int move_flag(Move m) { return m >> 12; }
constexpr bool is_capture(Move m) { return move_flag(m) & 4; }
constexpr bool is_promo(Move m) { return move_flag(m) & 8; }
constexpr PieceType promo_type(Move m) { return PieceType(KNIGHT + (move_flag(m) & 3)); }

struct MoveList {
    Move moves[256];
    int size = 0;
    void add(Move m) { moves[size++] = m; }
    Move* begin() { return moves; }
    Move* end() { return moves + size; }
};
