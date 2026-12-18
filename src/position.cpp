#include "position.h"
#include <algorithm>
#include <sstream>

namespace Zobrist {
Key psq[12][64], castling[16], ep[8], side;
}

namespace {
const std::string PIECE_CHARS = "PNBRQKpnbrqk";

// AND-ed into castling rights whenever a move touches that square.
int castle_mask(int s) {
    switch (s) {
        case A1: return ~WQ & 15;
        case E1: return ~(WK | WQ) & 15;
        case H1: return ~WK & 15;
        case A8: return ~BQ & 15;
        case E8: return ~(BK | BQ) & 15;
        case H8: return ~BK & 15;
        default: return 15;
    }
}
}  // namespace

void init_zobrist() {
    uint64_t s = 0x1234567890ABCDEFULL;
    auto next = [&] {  // splitmix64
        uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    };
    for (auto& p : Zobrist::psq) for (auto& k : p) k = next();
    for (auto& k : Zobrist::castling) k = next();
    for (auto& k : Zobrist::ep) k = next();
    Zobrist::side = next();
}

std::string square_name(int s) {
    return {char('a' + file_of(s)), char('1' + rank_of(s))};
}

std::string move_to_uci(Move m) {
    if (m == NO_MOVE) return "0000";
    std::string s = square_name(from_sq(m)) + square_name(to_sq(m));
    if (is_promo(m)) s += "nbrq"[promo_type(m) - KNIGHT];
    return s;
}

void Position::put(Piece p, int s) {
    bb[p] |= sq_bb(s);
    occ[color_of(p)] |= sq_bb(s);
    board[s] = p;
    st.key ^= Zobrist::psq[p][s];
}

void Position::remove(int s) {
    Piece p = board[s];
    bb[p] ^= sq_bb(s);
    occ[color_of(p)] ^= sq_bb(s);
    board[s] = NO_PIECE;
    st.key ^= Zobrist::psq[p][s];
}

void Position::move_piece(int from, int to) {
    Piece p = board[from];
    Bitboard ft = sq_bb(from) | sq_bb(to);
    bb[p] ^= ft;
    occ[color_of(p)] ^= ft;
    board[from] = NO_PIECE;
    board[to] = p;
    st.key ^= Zobrist::psq[p][from] ^ Zobrist::psq[p][to];
}

void Position::refresh_accumulator() {
    acc_idx = 0;
    if (g_nnue_track) nnue_refresh(accs[0], board);
}

bool Position::set_fen(const std::string& fen) {
    std::istringstream in(fen);
    std::string placement, side, castle, ep;
    in >> placement >> side >> castle >> ep;
    int half = 0, full = 1;
    in >> half >> full;

    for (auto& b : bb) b = 0;
    occ[WHITE] = occ[BLACK] = 0;
    for (auto& p : board) p = NO_PIECE;
    st = StateInfo{};
    history.clear();

    int rank = 7, file = 0;
    for (char c : placement) {
        if (c == '/') { --rank; file = 0; }
        else if (c >= '1' && c <= '8') file += c - '0';
        else {
            auto idx = PIECE_CHARS.find(c);
            if (idx == std::string::npos || file > 7 || rank < 0) return false;
            put(Piece(idx), rank * 8 + file++);
        }
    }
    stm = side == "b" ? BLACK : WHITE;
    for (char c : castle) {
        if (c == 'K') st.castling |= WK;
        if (c == 'Q') st.castling |= WQ;
        if (c == 'k') st.castling |= BK;
        if (c == 'q') st.castling |= BQ;
    }
    if (ep.size() == 2) st.ep = (ep[1] - '1') * 8 + (ep[0] - 'a');
    st.halfmove = half;
    fullmove = full;
    st.key = compute_key();
    refresh_accumulator();
    return popcount(bb[W_KING]) == 1 && popcount(bb[B_KING]) == 1;
}

std::string Position::fen() const {
    std::string s;
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            Piece p = board[r * 8 + f];
            if (p == NO_PIECE) { ++empty; continue; }
            if (empty) s += char('0' + empty), empty = 0;
            s += PIECE_CHARS[p];
        }
        if (empty) s += char('0' + empty);
        if (r) s += '/';
    }
    s += stm == WHITE ? " w " : " b ";
    std::string c;
    if (st.castling & WK) c += 'K';
    if (st.castling & WQ) c += 'Q';
    if (st.castling & BK) c += 'k';
    if (st.castling & BQ) c += 'q';
    s += c.empty() ? "-" : c;
    s += " " + (st.ep == NO_SQ ? std::string("-") : square_name(st.ep));
    s += " " + std::to_string(st.halfmove) + " " + std::to_string(fullmove);
    return s;
}

std::string Position::to_string() const {
    std::string s = "\n +---+---+---+---+---+---+---+---+\n";
    for (int r = 7; r >= 0; --r) {
        for (int f = 0; f < 8; ++f) {
            Piece p = board[r * 8 + f];
            s += std::string(" | ") + (p == NO_PIECE ? ' ' : PIECE_CHARS[p]);
        }
        s += " | " + std::to_string(r + 1) + "\n +---+---+---+---+---+---+---+---+\n";
    }
    s += "   a   b   c   d   e   f   g   h\n\nFen: " + fen() + "\n";
    std::ostringstream k;
    k << std::hex << std::uppercase << st.key;
    s += "Key: " + k.str() + "\n";
    return s;
}

Key Position::compute_key() const {
    Key k = 0;
    for (int s = 0; s < 64; ++s)
        if (board[s] != NO_PIECE) k ^= Zobrist::psq[board[s]][s];
    k ^= Zobrist::castling[st.castling];
    if (st.ep != NO_SQ) k ^= Zobrist::ep[file_of(st.ep)];
    if (stm == BLACK) k ^= Zobrist::side;
    return k;
}

bool Position::is_draw() const {
    if (st.halfmove >= 100) return true;

    // history[size-2], [size-4], ... are earlier positions with the same side to move.
    int n = std::min<int>(st.halfmove, int(history.size()));
    for (int i = 2; i <= n; i += 2)
        if (history[history.size() - i].key == st.key) return true;

    Bitboard heavy = bb[W_PAWN] | bb[B_PAWN] | bb[W_ROOK] | bb[B_ROOK] | bb[W_QUEEN] | bb[B_QUEEN];
    Bitboard minors = bb[W_KNIGHT] | bb[B_KNIGHT] | bb[W_BISHOP] | bb[B_BISHOP];
    return !heavy && popcount(minors) <= 1;
}

Bitboard Position::attackers_to(int s, Bitboard o) const {
    return (PawnAttacks[BLACK][s] & bb[W_PAWN])
         | (PawnAttacks[WHITE][s] & bb[B_PAWN])
         | (KnightAttacks[s] & (bb[W_KNIGHT] | bb[B_KNIGHT]))
         | (KingAttacks[s] & (bb[W_KING] | bb[B_KING]))
         | (bishop_attacks(s, o) & (bb[W_BISHOP] | bb[B_BISHOP] | bb[W_QUEEN] | bb[B_QUEEN]))
         | (rook_attacks(s, o) & (bb[W_ROOK] | bb[B_ROOK] | bb[W_QUEEN] | bb[B_QUEEN]));
}

bool Position::is_attacked(int s, Color by, Bitboard o) const {
    Bitboard queens = pieces(by, QUEEN);
    return (PawnAttacks[~by][s] & pieces(by, PAWN))
        || (KnightAttacks[s] & pieces(by, KNIGHT))
        || (KingAttacks[s] & pieces(by, KING))
        || (bishop_attacks(s, o) & (pieces(by, BISHOP) | queens))
        || (rook_attacks(s, o) & (pieces(by, ROOK) | queens));
}

void Position::make_move(Move m) {
    history.push_back(st);
    const int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    const Color us = stm;
    const Piece pc = board[from];

    st.captured = NO_PIECE;
    st.halfmove++;
    if (st.ep != NO_SQ) {
        st.key ^= Zobrist::ep[file_of(st.ep)];
        st.ep = NO_SQ;
    }

    PieceSq add[2], sub[3];
    int n_add = 0, n_sub = 0;
    sub[n_sub++] = {pc, from};
    add[n_add++] = {is_promo(m) ? make_piece(us, promo_type(m)) : pc, to};

    if (flag == EP_CAPTURE) {
        int cap = to + (us == WHITE ? -8 : 8);
        st.captured = board[cap];
        sub[n_sub++] = {st.captured, cap};
        remove(cap);
    } else if (is_capture(m)) {
        st.captured = board[to];
        sub[n_sub++] = {st.captured, to};
        remove(to);
    }

    move_piece(from, to);

    if (is_promo(m)) {
        remove(to);
        put(make_piece(us, promo_type(m)), to);
    } else if (flag == KING_CASTLE) {
        move_piece(from + 3, from + 1);
        sub[n_sub++] = {make_piece(us, ROOK), from + 3};
        add[n_add++] = {make_piece(us, ROOK), from + 1};
    } else if (flag == QUEEN_CASTLE) {
        move_piece(from - 4, from - 1);
        sub[n_sub++] = {make_piece(us, ROOK), from - 4};
        add[n_add++] = {make_piece(us, ROOK), from - 1};
    } else if (flag == DOUBLE_PUSH) {
        st.ep = (from + to) / 2;
        st.key ^= Zobrist::ep[file_of(st.ep)];
    }

    if (type_of(pc) == PAWN || st.captured != NO_PIECE) st.halfmove = 0;

    st.key ^= Zobrist::castling[st.castling];
    st.castling &= castle_mask(from) & castle_mask(to);
    st.key ^= Zobrist::castling[st.castling];

    stm = ~us;
    st.key ^= Zobrist::side;
    if (us == BLACK) ++fullmove;

    if (size_t(acc_idx + 1) >= accs.size()) accs.resize(accs.size() * 2);
    if (g_nnue_track) nnue_update(accs[acc_idx], accs[acc_idx + 1], add, n_add, sub, n_sub);
    ++acc_idx;
}

void Position::make_null_move() {
    history.push_back(st);
    if (st.ep != NO_SQ) {
        st.key ^= Zobrist::ep[file_of(st.ep)];
        st.ep = NO_SQ;
    }
    st.captured = NO_PIECE;
    st.halfmove = 0;  // repetitions can't span a null move
    stm = ~stm;
    st.key ^= Zobrist::side;
}

void Position::unmake_null_move() {
    stm = ~stm;
    st = history.back();
    history.pop_back();
}

void Position::unmake_move(Move m) {
    stm = ~stm;
    const Color us = stm;
    const int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    if (us == BLACK) --fullmove;

    if (is_promo(m)) {
        remove(to);
        put(make_piece(us, PAWN), to);
    } else if (flag == KING_CASTLE) {
        move_piece(from + 1, from + 3);
    } else if (flag == QUEEN_CASTLE) {
        move_piece(from - 1, from - 4);
    }

    move_piece(to, from);

    if (st.captured != NO_PIECE) {
        int cap = flag == EP_CAPTURE ? to + (us == WHITE ? -8 : 8) : to;
        put(st.captured, cap);
    }

    st = history.back();  // also restores the hash key
    history.pop_back();
    --acc_idx;
}
