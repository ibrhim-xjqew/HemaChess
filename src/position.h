#pragma once
#include <string>
#include <vector>
#include "bitboard.h"
#include "nnue_acc.h"

inline const char* START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

// Everything that can't be recomputed on unmake.
struct StateInfo {
    Key key = 0;
    int castling = 0;
    int ep = NO_SQ;
    int halfmove = 0;
    Piece captured = NO_PIECE;
};

class Position {
public:
    Position() { set_fen(START_FEN); }
    bool set_fen(const std::string& fen);
    std::string fen() const;
    std::string to_string() const;

    void make_move(Move m);
    void unmake_move(Move m);
    void make_null_move();    // pass the turn (for null move pruning)
    void unmake_null_move();
    bool has_non_pawn_material(Color c) const {
        return pieces(c, KNIGHT) | pieces(c, BISHOP) | pieces(c, ROOK) | pieces(c, QUEEN);
    }

    Bitboard pieces(Color c, PieceType pt) const { return bb[make_piece(c, pt)]; }
    Bitboard pieces(Color c) const { return occ[c]; }
    Bitboard occupied() const { return occ[WHITE] | occ[BLACK]; }
    Piece piece_on(int s) const { return board[s]; }
    Color side_to_move() const { return stm; }
    int king_sq(Color c) const { return lsb(bb[make_piece(c, KING)]); }
    int castling() const { return st.castling; }
    int ep_square() const { return st.ep; }
    int halfmove() const { return st.halfmove; }
    Key key() const { return st.key; }
    Key compute_key() const;  // from scratch, for debugging

    Bitboard attackers_to(int s, Bitboard occupancy) const;  // both colors
    bool is_attacked(int s, Color by, Bitboard occupancy) const;
    bool in_check() const { return is_attacked(king_sq(stm), ~stm, occupied()); }

    // Fifty-move rule, repetition (any earlier occurrence), or bare minor pieces.
    bool is_draw() const;

    // NNUE accumulator of the current position (kept up to date by make/unmake).
    const Accumulator& accumulator() const { return accs[acc_idx]; }
    void refresh_accumulator();

private:
    void put(Piece p, int s);
    void remove(int s);
    void move_piece(int from, int to);

    Bitboard bb[12] = {};
    Bitboard occ[2] = {};
    Piece board[64];
    Color stm = WHITE;
    int fullmove = 1;
    StateInfo st;
    std::vector<StateInfo> history;
    std::vector<Accumulator> accs = std::vector<Accumulator>(64);
    int acc_idx = 0;
};

void init_zobrist();
std::string square_name(int s);
std::string move_to_uci(Move m);
