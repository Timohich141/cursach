// storage.hpp - шаблонное хранилище записей в текстовых файлах
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include "util.hpp"

using namespace std;

namespace salon::storage {

// шаблон класса: хранилище объектов типа T в контейнере STL (vector)
template <class T>
class Repository {
public:
    using Ptr = shared_ptr<T>;
    using Parser = function<Ptr(const string&)>;

    Repository(string path, Parser parser) : path_(move(path)), parser_(move(parser)) {}

    void load() {
        items_.clear();
        nextId_ = 1;
        ifstream in(path_);
        if (!in.is_open()) return;  // файла ещё нет - коллекция пуста
        string line;
        int lineNo = 0;
        while (getline(in, line)) {
            ++lineNo;
            line = util::trim(line);
            if (line.empty() || line[0] == '#') continue;
            try {
                Ptr item = parser_(line);
                nextId_ = max(nextId_, item->id() + 1);
                items_.push_back(move(item));
            } catch (const AppException& e) {
                throw FileException(path_ + ", строка " + to_string(lineNo) + ": " + e.what());
            }
        }
        if (in.bad()) throw FileException("ошибка чтения файла " + path_);
    }

    void save() const {
        const filesystem::path p(path_);
        error_code ec;
        if (p.has_parent_path()) filesystem::create_directories(p.parent_path(), ec);
        ofstream out(path_, ios::trunc);
        if (!out.is_open()) throw FileException("не удалось открыть файл для записи: " + path_);
        for (const auto& item : items_) out << item->serialize() << '\n';
        out.flush();
        if (!out) throw FileException("ошибка записи в файл " + path_);
    }

    Ptr add(Ptr item) {
        if (!item) throw ValidationException("пустой объект");
        item->validate();
        if (item->id() == 0) item->setId(nextId_);
        nextId_ = max(nextId_, item->id() + 1);
        items_.push_back(item);
        try {
            save();
        } catch (...) {
            items_.pop_back();
            throw;
        }
        return item;
    }

    void remove(int id) {
        const auto it = find_if(items_.begin(), items_.end(), [id](const Ptr& p) { return p->id() == id; });
        if (it == items_.end()) throw NotFoundException("запись №" + to_string(id) + " не найдена");
        Ptr backup = *it;
        const auto pos = it - items_.begin();
        items_.erase(it);
        try {
            save();
        } catch (...) {
            items_.insert(items_.begin() + pos, backup);
            throw;
        }
    }

    // перегрузка метода find: по номеру и по предикату
    Ptr find(int id) const {
        const auto it = find_if(items_.begin(), items_.end(), [id](const Ptr& p) { return p->id() == id; });
        if (it == items_.end()) throw NotFoundException("запись №" + to_string(id) + " не найдена");
        return *it;
    }
    vector<Ptr> find(const function<bool(const T&)>& pred) const {
        vector<Ptr> out;
        for (const auto& p : items_)
            if (pred(*p)) out.push_back(p);
        return out;
    }

    const vector<Ptr>& all() const { return items_; }
    size_t size() const { return items_.size(); }

private:
    string path_;
    Parser parser_;
    vector<Ptr> items_;
    int nextId_ = 1;
};

// шаблонные функции: фильтрация и сортировка коллекций умных указателей
template <class T, class Pred>
vector<shared_ptr<T>> filterItems(const vector<shared_ptr<T>>& src, Pred pred) {
    vector<shared_ptr<T>> out;
    copy_if(src.begin(), src.end(), back_inserter(out),
                 [&](const shared_ptr<T>& p) { return pred(*p); });
    return out;
}

template <class T, class Cmp>
void sortItems(vector<shared_ptr<T>>& v, Cmp cmp) {
    stable_sort(v.begin(), v.end(), [&](const shared_ptr<T>& a, const shared_ptr<T>& b) { return cmp(*a, *b); });
}

}  // namespace salon::storage
