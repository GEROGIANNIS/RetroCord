#pragma once
// Allocation-free RFC 8259 tokenizer. The caller owns input and token storage.
// Tokens include their descendants in [index + 1, end).
struct RcJsonToken {
  int a, b, end;
  char type;
};
class RcJson {
  const char *text_;
  int size_, pos_, count_, capacity_;
  RcJsonToken *tokens_;
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static bool hex(char c) {
    return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
  }
  static int hexval(char c) {
    return digit(c) ? c - '0' : c >= 'a' ? c - 'a' + 10 : c - 'A' + 10;
  }
  void space() {
    while (pos_ < size_ && (text_[pos_] == ' ' || text_[pos_] == '\t' ||
                            text_[pos_] == '\r' || text_[pos_] == '\n'))
      ++pos_;
  }
  bool unicode(unsigned &value) {
    value = 0;
    if (size_ - pos_ < 4)
      return false;
    for (int n = 0; n < 4; ++n) {
      char c = text_[pos_++];
      if (!hex(c))
        return false;
      value = value * 16 + hexval(c);
    }
    return true;
  }
  bool string() {
    while (pos_ < size_) {
      unsigned char c = (unsigned char)text_[pos_++];
      if (c == '"')
        return true;
      if (c < 32)
        return false;
      if (c == '\\') {
        if (pos_ == size_)
          return false;
        char esc = text_[pos_++];
        if (esc == 'u') {
          unsigned v;
          if (!unicode(v))
            return false;
          if (v >= 0xd800 && v <= 0xdbff) {
            if (size_ - pos_ < 6 || text_[pos_] != '\\' ||
                text_[pos_ + 1] != 'u')
              return false;
            pos_ += 2;
            if (!unicode(v) || v < 0xdc00 || v > 0xdfff)
              return false;
          } else if (v >= 0xdc00 && v <= 0xdfff)
            return false;
        } else if (esc != '"' && esc != '\\' && esc != '/' && esc != 'b' &&
                   esc != 'f' && esc != 'n' && esc != 'r' && esc != 't')
          return false;
      } else if (c >= 128) {
        unsigned v;
        int n;
        unsigned minimum;
        if (c >= 0xc2 && c <= 0xdf) {
          v = c & 31;
          n = 1;
          minimum = 0x80;
        } else if (c >= 0xe0 && c <= 0xef) {
          v = c & 15;
          n = 2;
          minimum = 0x800;
        } else if (c >= 0xf0 && c <= 0xf4) {
          v = c & 7;
          n = 3;
          minimum = 0x10000;
        } else
          return false;
        if (size_ - pos_ < n)
          return false;
        while (n--) {
          unsigned char d = (unsigned char)text_[pos_++];
          if ((d & 0xc0) != 0x80)
            return false;
          v = (v << 6) | (d & 63);
        }
        if (v < minimum || v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff))
          return false;
      }
    }
    return false;
  }
  bool literal(const char *tail) {
    for (int i = 0; tail[i]; ++i)
      if (pos_ == size_ || text_[pos_++] != tail[i])
        return false;
    return true;
  }
  int value(int depth) {
    space();
    if (depth > 40 || pos_ == size_ || count_ == capacity_)
      return -1;
    int t = count_++;
    RcJsonToken &tok = tokens_[t];
    tok.a = pos_;
    char c = text_[pos_++];
    tok.type = c;
    if (c == '{' || c == '[') {
      space();
      char close = c == '{' ? '}' : ']';
      if (pos_ < size_ && text_[pos_] == close)
        ++pos_;
      else
        for (;;) {
          if (c == '{') {
            if (pos_ == size_ || text_[pos_] != '"' || value(depth + 1) < 0)
              return -1;
            space();
            if (pos_ == size_ || text_[pos_++] != ':')
              return -1;
          }
          if (value(depth + 1) < 0)
            return -1;
          space();
          if (pos_ == size_)
            return -1;
          char sep = text_[pos_++];
          if (sep == close)
            break;
          if (sep != ',')
            return -1;
          space();
        }
    } else if (c == '"') {
      if (!string())
        return -1;
    } else if (c == 't') {
      if (!literal("rue"))
        return -1;
    } else if (c == 'f') {
      if (!literal("alse"))
        return -1;
    } else if (c == 'n') {
      if (!literal("ull"))
        return -1;
    } else {
      if (c == '-') {
        if (pos_ == size_)
          return -1;
        c = text_[pos_++];
      }
      if (c == '0') {
        if (pos_ < size_ && digit(text_[pos_]))
          return -1;
      } else if (c >= '1' && c <= '9') {
        while (pos_ < size_ && digit(text_[pos_]))
          ++pos_;
      } else
        return -1;
      if (pos_ < size_ && text_[pos_] == '.') {
        ++pos_;
        int start = pos_;
        while (pos_ < size_ && digit(text_[pos_]))
          ++pos_;
        if (start == pos_)
          return -1;
      }
      if (pos_ < size_ && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
        ++pos_;
        if (pos_ < size_ && (text_[pos_] == '+' || text_[pos_] == '-'))
          ++pos_;
        int start = pos_;
        while (pos_ < size_ && digit(text_[pos_]))
          ++pos_;
        if (start == pos_)
          return -1;
      }
    }
    tok.b = pos_;
    tok.end = count_;
    return t;
  }

public:
  RcJson(RcJsonToken *tokens, int capacity)
      : text_(0), size_(0), pos_(0), count_(0), capacity_(capacity),
        tokens_(tokens) {}
  bool parse(const char *input, int size) {
    text_ = input;
    size_ = size;
    pos_ = count_ = 0;
    if (!input || size < 0 || size > 262144 || !tokens_ || capacity_ < 1 ||
        value(0) < 0) {
      count_ = 0;
      return false;
    }
    space();
    if (pos_ != size_) {
      count_ = 0;
      return false;
    }
    return true;
  }
  int count() const { return count_; }
};
// Snowflakes stay decimal strings. Do not convert through double or 32-bit
// ints.
inline bool rc_snowflake(const char *s) {
  if (!s || !*s || *s == '0')
    return false;
  int n = 0;
  while (s[n]) {
    if (s[n] < '0' || s[n] > '9' || n == 20)
      return false;
    ++n;
  }
  if (n < 20)
    return true;
  const char *max = "18446744073709551615";
  for (int i = 0; i < 20; ++i) {
    if (s[i] < max[i])
      return true;
    if (s[i] > max[i])
      return false;
  }
  return true;
}

// Decode a token from a successfully parsed document to bounded UTF-16.
// A false return leaves a terminated prefix, without splitting surrogate pairs.
// display=true normalizes newlines/controls for a native EDIT control.
inline bool rc_json_string16(const char *input, int size,
                             const RcJsonToken &token, unsigned short *out,
                             int cap, bool display = true) {
  if (!out || cap < 1)
    return false;
  out[0] = 0;
  if (!input || token.type != '"' || token.a < 0 || token.b > size ||
      token.b - token.a < 2)
    return false;
  int p = token.a + 1, end = token.b - 1, n = 0;
  while (p < end) {
    unsigned v = (unsigned char)input[p++];
    if (v == '\\') {
      if (p == end)
        return false;
      v = (unsigned char)input[p++];
      if (v == 'u') {
        if (end - p < 4)
          return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
          char c = input[p++];
          int d = c >= '0' && c <= '9'   ? c - '0'
                  : c >= 'a' && c <= 'f' ? c - 'a' + 10
                  : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                         : -1;
          if (d < 0)
            return false;
          v = v * 16 + d;
        }
        if (v >= 0xd800 && v <= 0xdbff) {
          if (end - p < 6 || input[p] != '\\' || input[p + 1] != 'u')
            return false;
          p += 2;
          unsigned low = 0;
          for (int k = 0; k < 4; ++k) {
            char c = input[p++];
            int d = c >= '0' && c <= '9'   ? c - '0'
                    : c >= 'a' && c <= 'f' ? c - 'a' + 10
                    : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                           : -1;
            if (d < 0)
              return false;
            low = low * 16 + d;
          }
          if (low < 0xdc00 || low > 0xdfff)
            return false;
          v = 0x10000 + ((v - 0xd800) << 10) + (low - 0xdc00);
        } else if (v >= 0xdc00 && v <= 0xdfff)
          return false;
      } else if (v == 'n')
        v = '\n';
      else if (v == 'r')
        v = '\r';
      else if (v == 't')
        v = '\t';
      else if (v == 'b')
        v = '\b';
      else if (v == 'f')
        v = '\f';
      else if (v != '"' && v != '\\' && v != '/')
        return false;
    } else if (v >= 128) {
      unsigned minimum;
      int extra;
      if (v >= 0xc2 && v <= 0xdf) {
        v &= 31;
        extra = 1;
        minimum = 0x80;
      } else if (v >= 0xe0 && v <= 0xef) {
        v &= 15;
        extra = 2;
        minimum = 0x800;
      } else if (v >= 0xf0 && v <= 0xf4) {
        v &= 7;
        extra = 3;
        minimum = 0x10000;
      } else
        return false;
      if (end - p < extra)
        return false;
      while (extra--) {
        unsigned c = (unsigned char)input[p++];
        if ((c & 0xc0) != 0x80)
          return false;
        v = (v << 6) | (c & 63);
      }
      if (v < minimum || v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff))
        return false;
    }
    if (display) {
      if (v == '\r')
        continue;
      if (v == '\t' || v == '\b' || v == '\f')
        v = ' ';
      else if (v < 32 && v != '\n')
        v = 0xfffd;
    }
    int need = (v > 0xffff || (display && v == '\n')) ? 2 : 1;
    if (n + need >= cap) {
      out[n] = 0;
      return false;
    }
    if (display && v == '\n') {
      out[n++] = 13;
      out[n++] = 10;
    } else if (v > 0xffff) {
      v -= 0x10000;
      out[n++] = (unsigned short)(0xd800 + (v >> 10));
      out[n++] = (unsigned short)(0xdc00 + (v & 1023));
    } else
      out[n++] = (unsigned short)v;
    out[n] = 0;
  }
  return true;
}
