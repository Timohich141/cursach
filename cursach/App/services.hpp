// services.hpp - бизнес-логика, паттерны, отчёты
#pragma once
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "models.hpp"
#include "storage.hpp"

using namespace std;

namespace salon::services {

using models::Car;
using models::CarStatus;
using models::Client;
using models::Employee;
using models::PaymentType;
using models::Role;
using models::Sale;

// ---------- паттерн «Стратегия»: способы сортировки автомобилей ----------
class SortStrategy {
public:
    virtual ~SortStrategy() = default;
    virtual bool less(const Car& a, const Car& b) const = 0;
    virtual string name() const = 0;
};
class ByPrice : public SortStrategy {
public:
    bool less(const Car& a, const Car& b) const override { return a < b; }  // operator<
    string name() const override { return "по цене"; }
};
class ByYear : public SortStrategy {
public:
    bool less(const Car& a, const Car& b) const override { return a.year() < b.year(); }
    string name() const override { return "по году выпуска"; }
};
class ByBrand : public SortStrategy {
public:
    bool less(const Car& a, const Car& b) const override {
        return util::toLowerUtf8(a.brand() + a.model()) < util::toLowerUtf8(b.brand() + b.model());
    }
    string name() const override { return "по марке и модели"; }
};
inline unique_ptr<SortStrategy> makeSortStrategy(int choice) {
    switch (choice) {
        case 1: return make_unique<ByPrice>();
        case 2: return make_unique<ByYear>();
        default: return make_unique<ByBrand>();
    }
}

// ---------- паттерн «Одиночка»: сервис авторизации ----------
class AuthService {
public:
    static AuthService& instance() {
        static AuthService inst;
        return inst;
    }
    AuthService(const AuthService&) = delete;
    AuthService& operator=(const AuthService&) = delete;

    void login(const storage::Repository<Employee>& staff, const string& login, const string& password) {
        const auto found = staff.find([&](const Employee& e) { return e.login() == login; });
        if (found.empty() || found.front()->passwordHash() != util::hashPassword(login, password))
            throw AuthException("неверный логин или пароль");
        current_ = found.front();
    }
    void logout() { current_.reset(); }
    bool isLoggedIn() const { return static_cast<bool>(current_); }
    const Employee& current() const {
        if (!current_) throw AuthException("пользователь не авторизован");
        return *current_;
    }

private:
    AuthService() = default;
    shared_ptr<Employee> current_;  // умный указатель
};

// ---------- динамический массив в пользовательском классе (правило трёх) ----------
class MonthlyTotals {
public:
    explicit MonthlyTotals(size_t n = 12) : size_(n), data_(new double[n]()) {}  // n элементов, заполненных нулями
    MonthlyTotals(const MonthlyTotals& o) : size_(o.size_), data_(new double[o.size_]) {
        copy(o.data_, o.data_ + size_, data_);
    }
    MonthlyTotals& operator=(const MonthlyTotals& o) {
        if (this != &o) {
            double* fresh = new double[o.size_];
            copy(o.data_, o.data_ + o.size_, fresh);
            delete[] data_;
            data_ = fresh;
            size_ = o.size_;
        }
        return *this;
    }
    ~MonthlyTotals() { delete[] data_; }

    double& operator[](size_t i) {
        if (i >= size_) throw out_of_range("индекс вне диапазона");
        return data_[i];
    }
    double operator[](size_t i) const {
        if (i >= size_) throw out_of_range("индекс вне диапазона");
        return data_[i];
    }
    MonthlyTotals& operator+=(const MonthlyTotals& o) {
        for (size_t i = 0; i < size_ && i < o.size_; ++i) data_[i] += o.data_[i];
        return *this;
    }
    size_t size() const { return size_; }

private:
    size_t size_;
    double* data_;
};

// ---------- отчёт о продажах ----------
class SalesReport {
public:
    SalesReport(const vector<shared_ptr<Sale>>& sales, const storage::Repository<Employee>& staff,
                string from, string to)
        : from_(move(from)), to_(move(to)),
          firstMonth_(monthIndex(from_)), monthly_(static_cast<size_t>(monthIndex(to_) - firstMonth_ + 1)) {
        for (const auto& s : sales) {
            ++count_;
            total_ += s->finalPrice();
            string who = "сотрудник №" + to_string(s->employeeId());
            try { who = staff.find(s->employeeId())->fullName(); } catch (const NotFoundException&) {}
            byEmployee_[who] += s->finalPrice();
            monthly_[static_cast<size_t>(monthIndex(s->date()) - firstMonth_)] += s->finalPrice();
        }
    }
    int count() const { return count_; }
    double total() const { return total_; }

    friend ostream& operator<<(ostream& os, const SalesReport& r) {
        os << "\n========== ОТЧЁТ О ПРОДАЖАХ ==========\n"
           << "Период: " << r.from_ << " .. " << r.to_ << "\n"
           << "Количество сделок: " << r.count_ << "\n"
           << "Общая выручка: " << util::money(r.total_) << " руб.\n";
        if (r.count_ > 0) {
            os << "\nВыручка по сотрудникам:\n";
            for (const auto& [name, sum] : r.byEmployee_) os << "  " << util::pad(name, 30) << util::money(sum) << "\n";
            os << "\nВыручка по месяцам:\n";
            for (size_t m = 0; m < r.monthly_.size(); ++m)
                if (r.monthly_[m] > 0) os << "  " << util::pad(monthName(r.firstMonth_ + static_cast<int>(m)), 10)
                                         << util::money(r.monthly_[m]) << "\n";
        }
        return os;
    }

private:
    // номер месяца от начала летоисчисления: год * 12 + (месяц - 1)
    static int monthIndex(const string& date) { return stoi(date.substr(0, 4)) * 12 + stoi(date.substr(5, 2)) - 1; }
    static string monthName(int index) {
        const int month = index % 12 + 1;
        return to_string(index / 12) + "-" + (month < 10 ? "0" : "") + to_string(month);
    }
    string from_, to_;
    int count_ = 0;
    double total_ = 0.0;
    map<string, double> byEmployee_;
    int firstMonth_;
    MonthlyTotals monthly_;  // размер массива = число месяцев в периоде
};

// ---------- главный сервис приложения ----------
class SalonService {
public:
    SalonService()
        : cars_("data/cars.txt", models::CarFactory::fromLine),
          clients_("data/clients.txt", Client::fromLine),
          staff_("data/employees.txt", models::EmployeeFactory::fromLine),
          sales_("data/sales.txt", Sale::fromLine) {}

    void load() {
        cars_.load();
        clients_.load();
        staff_.load();
        sales_.load();
        if (staff_.size() == 0) {
            staff_.add(models::EmployeeFactory::create(Role::Admin, 0, "Администратор", "+375 29 000-00-00", "admin",
                                                       util::hashPassword("admin", "admin123")));
            defaultAdmin_ = true;
        }
    }
    bool defaultAdminCreated() const { return defaultAdmin_; }

    storage::Repository<Car>& cars() { return cars_; }
    storage::Repository<Client>& clients() { return clients_; }
    storage::Repository<Employee>& staff() { return staff_; }
    storage::Repository<Sale>& sales() { return sales_; }

    // ----- автомобили -----
    shared_ptr<Car> addCar(shared_ptr<Car> car) {
        car->validate();
        if (!cars_.find([&](const Car& c) { return c.vin() == car->vin(); }).empty())
            throw ValidationException("автомобиль с таким VIN уже существует");
        return cars_.add(move(car));
    }
    void removeCar(int id) {
        const auto car = cars_.find(id);
        if (car->status() == CarStatus::Sold || !sales_.find([&](const Sale& s) { return s.carId() == id; }).empty())
            throw ValidationException("нельзя удалить автомобиль, участвующий в сделке");
        cars_.remove(id);
    }
    // перегруженные методы поиска
    vector<shared_ptr<Car>> searchCars(const string& text) const {
        return storage::filterItems(cars_.all(), [&](const Car& c) {
            return util::containsIgnoreCase(c.vin() + " " + c.brand() + " " + c.model() + " " + c.color(), text);
        });
    }
    vector<shared_ptr<Car>> searchCars(double minPrice, double maxPrice) const {
        return storage::filterItems(cars_.all(), [&](const Car& c) { return c.price() >= minPrice && c.price() <= maxPrice; });
    }
    vector<shared_ptr<Car>> filterCars(CarStatus st) const {
        return storage::filterItems(cars_.all(), [&](const Car& c) { return c.status() == st; });
    }
    vector<shared_ptr<Car>> sortedCars(const SortStrategy& strategy, bool ascending) const {
        auto v = cars_.all();
        storage::sortItems(v, [&](const Car& a, const Car& b) { return ascending ? strategy.less(a, b) : strategy.less(b, a); });
        return v;
    }

    // ----- клиенты -----
    shared_ptr<Client> addClient(shared_ptr<Client> c) { return clients_.add(move(c)); }
    void removeClient(int id) {
        clients_.find(id);
        if (!sales_.find([&](const Sale& s) { return s.clientId() == id; }).empty())
            throw ValidationException("нельзя удалить клиента, у которого есть сделки");
        clients_.remove(id);
    }
    vector<shared_ptr<Client>> searchClients(const string& text) const {
        return storage::filterItems(clients_.all(), [&](const Client& c) {
            return util::containsIgnoreCase(c.fullName() + " " + c.phone() + " " + c.email(), text);
        });
    }

    // ----- сотрудники -----
    shared_ptr<Employee> addEmployee(Role role, const string& name, const string& phone,
                                          const string& login, const string& password) {
        checkLogin(login);
        checkPassword(password);
        if (!staff_.find([&](const Employee& e) { return e.login() == login; }).empty())
            throw ValidationException("сотрудник с таким логином уже существует");
        // символ-разделитель «|» в ФИО и телефоне заменяется пробелом, иначе испортится файл
        return staff_.add(models::EmployeeFactory::create(role, 0, util::sanitize(name), util::sanitize(phone), login,
                                                          util::hashPassword(login, password)));
    }
    void removeEmployee(int id, int currentUserId) {
        const auto e = staff_.find(id);
        if (id == currentUserId) throw ValidationException("нельзя удалить собственную учётную запись");
        if (e->role() == Role::Admin &&
            staff_.find([](const Employee& x) { return x.role() == Role::Admin; }).size() == 1)
            throw ValidationException("нельзя удалить последнего администратора");
        if (!sales_.find([&](const Sale& s) { return s.employeeId() == id; }).empty())
            throw ValidationException("нельзя удалить сотрудника, оформлявшего сделки");
        staff_.remove(id);
    }
    void changePassword(int employeeId, const string& newPassword) {
        checkPassword(newPassword);
        const auto e = staff_.find(employeeId);
        e->setPasswordHash(util::hashPassword(e->login(), newPassword));
        staff_.save();
    }

    // ----- оформление заказа (продажа) -----
    shared_ptr<Sale> sellCar(int carId, int clientId, PaymentType pay, const Employee& seller) {
        const auto car = cars_.find(carId);
        clients_.find(clientId);
        if (car->status() != CarStatus::Available)
            throw ValidationException("автомобиль недоступен для продажи (статус: " + models::toRu(car->status()) + ")");
        auto sale = make_shared<Sale>(0, carId, clientId, seller.id(), util::today(), car->finalPrice(), pay);
        sales_.add(sale);
        car->setStatus(CarStatus::Sold);
        try {
            cars_.save();
        } catch (...) {
            car->setStatus(CarStatus::Available);
            sales_.remove(sale->id());
            throw;
        }
        return sale;
    }

    SalesReport makeReport(const string& from, const string& to) const {
        if (!util::isDate(from) || !util::isDate(to)) throw ValidationException("дата должна быть в формате ГГГГ-ММ-ДД");
        if (from > to) throw ValidationException("начало периода позже его окончания");
        const auto selected = storage::filterItems(sales_.all(), [&](const Sale& s) { return s.date() >= from && s.date() <= to; });
        return SalesReport(selected, staff_, from, to);
    }

    // ----- заказ (документ) -----
    void printReceipt(ostream& os, const Sale& s) const {
        const auto car = cars_.find(s.carId());
        const auto client = clients_.find(s.clientId());
        const auto seller = staff_.find(s.employeeId());
        os << "\n========== ЗАКАЗ-НАРЯД № " << s.id() << " ==========\n"
           << "Дата:        " << s.date() << "\n"
           << "Автомобиль:  " << car->brand() << " " << car->model() << ", " << car->year() << " г., " << car->color() << "\n"
           << "VIN:         " << car->vin() << "\n"
           << "Клиент:      " << client->fullName() << ", тел. " << client->phone() << "\n"
           << "Цена по прайсу: " << util::money(car->price()) << " руб.\n"
           << "Скидка:      " << static_cast<int>(car->discountRate() * 100) << " %\n"
           << "ИТОГО:       " << util::money(s.finalPrice()) << " руб.\n"
           << "Оплата:      " << models::toRu(s.payment()) << "\n"
           << "Оформил:     " << seller->fullName() << "\n"
           << "======================================\n";
    }
    string saveReceipt(const Sale& s) const {
        const string path = "reports/receipt_" + to_string(s.id()) + ".txt";
        error_code ec;
        filesystem::create_directories("reports", ec);
        ofstream out(path, ios::trunc);
        if (!out.is_open()) throw FileException("не удалось создать файл " + path);
        printReceipt(out, s);
        out.flush();
        if (!out) throw FileException("ошибка записи в файл " + path);
        return path;
    }

    // ----- изменение автомобиля: проданный автомобиль не редактируется -----
    shared_ptr<Car> editableCar(int id) {
        const auto car = cars_.find(id);
        if (car->status() == CarStatus::Sold) throw ValidationException("проданный автомобиль изменять нельзя");
        return car;
    }
    void setCarStatus(int id, CarStatus st) {
        const auto car = editableCar(id);
        if (st == CarStatus::Sold) throw ValidationException("статус «продан» ставится только при оформлении продажи");
        car->setStatus(st);
        cars_.save();
    }

private:
    // логин: от 3 до 20 латинских букв, цифр и знаков подчёркивания
    static void checkLogin(const string& login) {
        if (login.size() < 3 || login.size() > 20)
            throw ValidationException("логин должен содержать от 3 до 20 символов");
        for (char c : login)
            if (!isalnum(static_cast<unsigned char>(c)) && c != '_')
                throw ValidationException("логин может содержать только латинские буквы, цифры и «_»");
    }
    static void checkPassword(const string& p) {
        if (p.size() < 6) throw ValidationException("пароль должен содержать не менее 6 символов");
    }
    storage::Repository<Car> cars_;
    storage::Repository<Client> clients_;
    storage::Repository<Employee> staff_;
    storage::Repository<Sale> sales_;
    bool defaultAdmin_ = false;
};

}  // namespace salon::services
