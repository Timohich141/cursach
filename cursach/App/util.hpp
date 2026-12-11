// util.hpp - исключения и вспомогательные функции
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <conio.h>   // _getch() - чтение нажатой клавиши без отображения
#include <io.h>      // _isatty()
#else
#include <termios.h> // отключение эха терминала при вводе пароля
#include <unistd.h>
#endif

using namespace std;  // встроенное пространство имён стандартной библиотеки

namespace salon {

// ---------- собственные классы исключений ----------
class AppException : public runtime_error {
public:
    explicit AppException(const string& msg) : runtime_error(msg) {}
};
class ValidationException : public AppException { public: using AppException::AppException; };
class FileException : public AppException { public: using AppException::AppException; };
class AuthException : public AppException { public: using AppException::AppException; };
class NotFoundException : public AppException { public: using AppException::AppException; };
class InputAbortedException : public AppException {
public:
    InputAbortedException() : AppException("ввод данных прерван") {}
};

// ---------- собственное пространство имён утилит ----------
namespace util {

inline string trim(const string& s) {
    const char* ws = " \t\r\n";
    const auto b = s.find_first_not_of(ws);
    if (b == string::npos) return "";
    const auto e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

inline vector<string> split(const string& s, char delim) {
    vector<string> out;
    string cur;
    istringstream ss(s);
    while (getline(ss, cur, delim)) out.push_back(cur);
    if (!s.empty() && s.back() == delim) out.push_back("");
    return out;
}

// запрещённые в файле символы заменяются пробелом
inline string sanitize(string s) {
    for (char& c : s)
        if (c == '|' || c == '\n' || c == '\r') c = ' ';
    return trim(s);
}

inline string toUpperAscii(string s) {
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

// приведение к нижнему регистру для ASCII и кириллицы в UTF-8
inline string toLowerUtf8(const string& s) {
    string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            r += static_cast<char>(tolower(c));
        } else if (c == 0xD0 && i + 1 < s.size()) {
            const unsigned char d = static_cast<unsigned char>(s[++i]);
            if (d >= 0x90 && d <= 0x9F) { r += static_cast<char>(0xD0); r += static_cast<char>(d + 0x20); }
            else if (d >= 0xA0 && d <= 0xAF) { r += static_cast<char>(0xD1); r += static_cast<char>(d - 0x20); }
            else if (d == 0x81) { r += static_cast<char>(0xD1); r += static_cast<char>(0x91); }
            else { r += static_cast<char>(0xD0); r += static_cast<char>(d); }
        } else {
            r += static_cast<char>(c);
        }
    }
    return r;
}

inline bool containsIgnoreCase(const string& hay, const string& needle) {
    return toLowerUtf8(hay).find(toLowerUtf8(needle)) != string::npos;
}

inline size_t utf8Length(const string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

// выравнивание текста по ширине с учётом UTF-8
inline string pad(const string& s, size_t width) {
    const size_t n = utf8Length(s);
    return n >= width ? s + " " : s + string(width - n, ' ');
}

inline string money(double v) {
    ostringstream os;
    os << fixed << setprecision(2) << v;
    return os.str();
}

inline string today() {
    time_t t = time(nullptr);
    tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &t);
#else
    localtime_r(&t, &parts);
#endif
    char buf[16];
    strftime(buf, sizeof buf, "%Y-%m-%d", &parts);
    return buf;
}

inline int currentYear() { return stoi(today().substr(0, 4)); }

inline bool isDate(const string& s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (size_t i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!isdigit(static_cast<unsigned char>(s[i]))) return false;
    const int y = stoi(s.substr(0, 4));
    const int m = stoi(s.substr(5, 2));
    const int d = stoi(s.substr(8, 2));
    if (m < 1 || m > 12 || d < 1) return false;
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return d <= days[m - 1] + (m == 2 && leap ? 1 : 0);
}

inline int toInt(const string& s, const string& field) {
    try {
        size_t pos = 0;
        const int v = stoi(s, &pos);
        if (pos != s.size()) throw invalid_argument("tail");
        return v;
    } catch (const exception&) {
        throw ValidationException("поле «" + field + "» должно быть целым числом");
    }
}

inline double toDouble(string s, const string& field) {
    replace(s.begin(), s.end(), ',', '.');
    try {
        size_t pos = 0;
        const double v = stod(s, &pos);
        if (pos != s.size()) throw invalid_argument("tail");
        return v;
    } catch (const exception&) {
        throw ValidationException("поле «" + field + "» должно быть числом");
    }
}

inline void requireNonEmpty(const string& v, const string& field) {
    if (trim(v).empty()) throw ValidationException("поле «" + field + "» не может быть пустым");
}

inline void requireFieldCount(const vector<string>& f, size_t n) {
    if (f.size() != n) throw ValidationException("неверное число полей в записи");
}

// ---------- хеширование пароля (SHA-256) ----------
inline string sha256(const string& msg) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    vector<uint8_t> data(msg.begin(), msg.end());
    const uint64_t bitLen = static_cast<uint64_t>(msg.size()) * 8;
    data.push_back(0x80);
    while (data.size() % 64 != 56) data.push_back(0);
    for (int i = 7; i >= 0; --i) data.push_back(static_cast<uint8_t>(bitLen >> (i * 8)));
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < data.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(data[off + 4 * i]) << 24) | (uint32_t(data[off + 4 * i + 1]) << 16) |
                   (uint32_t(data[off + 4 * i + 2]) << 8) | uint32_t(data[off + 4 * i + 3]);
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    ostringstream os;
    for (uint32_t v : h) os << hex << setw(8) << setfill('0') << v;
    return os.str();
}

// пароль хранится только в виде хеша; логин играет роль соли
inline string hashPassword(const string& login, const string& password) {
    return sha256(login + ":" + password);
}

// ---------- ввод данных с контролем ошибок ----------
inline string readLineFrom(istream& is, ostream& os, const string& prompt) {
    os << prompt << flush;
    string line;
    if (!getline(is, line)) throw InputAbortedException();
    return trim(line);
}

inline string readLine(const string& prompt) { return readLineFrom(cin, cout, prompt); }

inline int readInt(const string& prompt, int lo, int hi) {
    for (;;) {
        try {
            const int v = toInt(readLine(prompt), "значение");
            if (v < lo || v > hi)
                throw ValidationException("допустимый диапазон: " + to_string(lo) + ".." + to_string(hi));
            return v;
        } catch (const ValidationException& e) {
            cout << "Ошибка: " << e.what() << "\n";
        }
    }
}

// ввод пароля: вместо символов на экране выводятся звёздочки, Backspace стирает последний символ
inline string readPassword(const string& prompt) {
    cout << prompt << flush;
    string password;
#ifdef _WIN32
    const bool tty = _isatty(_fileno(stdin)) != 0;
#else
    const bool tty = isatty(STDIN_FILENO) != 0;
#endif
    if (!tty) {  // ввод перенаправлен из файла: читаем строку, но на экран выводим только звёздочки
        if (!getline(cin, password)) throw InputAbortedException();
        if (!password.empty() && password.back() == '\r') password.pop_back();
        cout << string(utf8Length(password), '*') << "\n";
        return password;
    }
#ifndef _WIN32
    termios old{};
    tcgetattr(STDIN_FILENO, &old);
    termios raw = old;
    raw.c_lflag &= ~(ICANON | ECHO);  // посимвольный ввод без эха
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
#endif
    size_t stars = 0;
    for (;;) {
#ifdef _WIN32
        int c = _getch();
        if (c == 0 || c == 0xE0) { _getch(); continue; }  // стрелки и функциональные клавиши
#else
        unsigned char ch = 0;
        int c = read(STDIN_FILENO, &ch, 1) == 1 ? ch : -1;
#endif
        if (c == -1 || c == '\r' || c == '\n') break;
        if (c == 8 || c == 127) {  // Backspace: удалить последний символ UTF-8 целиком
            if (stars == 0) continue;
            while (!password.empty() && (static_cast<unsigned char>(password.back()) & 0xC0) == 0x80) password.pop_back();
            password.pop_back();
            --stars;
            cout << "\b \b" << flush;
            continue;
        }
        if (c < 32) continue;  // прочие управляющие символы
        password += static_cast<char>(c);
        if ((c & 0xC0) != 0x80) { ++stars; cout << '*' << flush; }  // одна звёздочка на символ
    }
#ifndef _WIN32
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
#endif
    cout << "\n";
    return password;
}

}  // namespace util
}  // namespace salon
