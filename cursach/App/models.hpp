// models.hpp - классы предметной области (иерархия наследования)
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "util.hpp"

using namespace std;

namespace salon::models {

enum class Role { Admin = 0, Manager = 1 };
enum class CarStatus { Available = 0, Reserved = 1, Sold = 2 };
enum class PaymentType { Cash = 0, Card = 1, Credit = 2 };

// перегруженные функции преобразования перечислений в текст
inline string toRu(Role r) { return r == Role::Admin ? "администратор" : "менеджер"; }
inline string toRu(CarStatus s) {
    switch (s) {
        case CarStatus::Available: return "в наличии";
        case CarStatus::Reserved: return "зарезервирован";
        default: return "продан";
    }
}
inline string toRu(PaymentType p) {
    switch (p) {
        case PaymentType::Cash: return "наличные";
        case PaymentType::Card: return "карта";
        default: return "кредит";
    }
}

// шаблонная функция преобразования числа в перечисление с проверкой
template <typename E>
E enumFromInt(int v, int maxValue, const string& field) {
    if (v < 0 || v > maxValue) throw ValidationException("недопустимое значение поля «" + field + "»");
    return static_cast<E>(v);
}

// ================= уровень 1: абстрактный базовый класс =================
class Entity {
public:
    explicit Entity(int id = 0) : id_(id) { ++liveCount_; }
    Entity(const Entity& other) : id_(other.id_) { ++liveCount_; }
    Entity& operator=(const Entity&) = default;
    virtual ~Entity() { --liveCount_; }

    int id() const { return id_; }             // встроенная (inline) функция
    void setId(int id) { id_ = id; }

    virtual string typeName() const = 0;  // чисто виртуальные функции
    virtual string serialize() const = 0;
    virtual void print(ostream& os) const = 0;
    virtual void validate() const = 0;

    static int liveCount() { return liveCount_; }  // статический метод

    // дружественная функция: полиморфный вывод любого объекта
    friend ostream& operator<<(ostream& os, const Entity& e) {
        e.print(os);
        return os;
    }

private:
    int id_;
    static inline int liveCount_ = 0;          // статическое поле
};

// ================= уровень 2: человек =================
class Person : public Entity {
public:
    Person(int id, string fullName, string phone)
        : Entity(id), fullName_(move(fullName)), phone_(move(phone)) {}

    const string& fullName() const { return fullName_; }
    const string& phone() const { return phone_; }
    void setFullName(const string& v) { checkName(v); fullName_ = util::sanitize(v); }
    void setPhone(const string& v) { checkPhone(v); phone_ = util::sanitize(v); }

    void validate() const override { checkName(fullName_); checkPhone(phone_); }
    void print(ostream& os) const override {
        os << util::pad(to_string(id()), 5) << util::pad(fullName_, 30) << util::pad(phone_, 19);
    }

protected:
    static void checkName(const string& v) { util::requireNonEmpty(v, "ФИО"); }
    static void checkPhone(const string& v) {
        util::requireNonEmpty(v, "телефон");
        int digits = 0;
        for (char c : v) {
            if (isdigit(static_cast<unsigned char>(c))) ++digits;
            else if (c != '+' && c != '-' && c != ' ' && c != '(' && c != ')')
                throw ValidationException("телефон содержит недопустимые символы");
        }
        if (digits < 7 || digits > 15) throw ValidationException("телефон должен содержать от 7 до 15 цифр");
    }
    string fullName_, phone_;
};

// ================= уровень 3: клиент =================
class Client : public Person {
public:
    Client() : Person(0, "", ""), email_("") {}
    Client(int id, string fullName, string phone, string email)
        : Person(id, move(fullName), move(phone)), email_(move(email)) {}

    const string& email() const { return email_; }
    void setEmail(const string& v) { checkEmail(v); email_ = util::sanitize(v); }

    string typeName() const override { return "CLIENT"; }
    string serialize() const override {
        return typeName() + "|" + to_string(id()) + "|" + fullName_ + "|" + phone_ + "|" + email_;
    }
    void print(ostream& os) const override { Person::print(os); os << email_; }
    void validate() const override { Person::validate(); checkEmail(email_); }

    static shared_ptr<Client> fromLine(const string& line) {
        const auto f = util::split(line, '|');
        util::requireFieldCount(f, 5);
        if (f[0] != "CLIENT") throw ValidationException("ожидалась запись клиента");
        auto c = make_shared<Client>(util::toInt(f[1], "номер"), f[2], f[3], f[4]);
        c->validate();
        return c;
    }

private:
    static void checkEmail(const string& v) {
        const auto at = v.find('@');
        if (at == string::npos || at == 0 || v.find('.', at) == string::npos)
            throw ValidationException("некорректный адрес электронной почты");
    }
    string email_;
};

// перегруженный оператор ввода: интерактивное заполнение клиента с контролем ошибок
inline istream& operator>>(istream& is, Client& c) {
    auto ask = [&](const string& prompt, auto setter) {
        for (;;) {
            const string s = util::readLineFrom(is, cout, prompt);
            try {
                setter(s);
                return;
            } catch (const ValidationException& e) {
                cout << "Ошибка: " << e.what() << "\n";
            }
        }
    };
    ask("ФИО: ", [&](const string& s) { c.setFullName(s); });
    ask("Телефон: ", [&](const string& s) { c.setPhone(s); });
    ask("E-mail: ", [&](const string& s) { c.setEmail(s); });
    return is;
}

// ================= уровень 3: сотрудник (абстрактный) =================
class Employee : public Person {
public:
    Employee(int id, string fullName, string phone, string login, string passwordHash)
        : Person(id, move(fullName), move(phone)),
          login_(move(login)), passwordHash_(move(passwordHash)) {}

    const string& login() const { return login_; }
    const string& passwordHash() const { return passwordHash_; }
    void setPasswordHash(string h) { passwordHash_ = move(h); }

    virtual Role role() const = 0;
    virtual bool canManageCatalog() const = 0;
    virtual bool canManageStaff() const = 0;

    string serialize() const override {
        return typeName() + "|" + to_string(id()) + "|" + fullName_ + "|" + phone_ + "|" + login_ + "|" + passwordHash_;
    }
    void print(ostream& os) const override {
        Person::print(os);
        os << util::pad(login_, 14) << toRu(role());
    }
    void validate() const override {
        Person::validate();
        util::requireNonEmpty(login_, "логин");
        if (passwordHash_.size() != 64) throw ValidationException("повреждён хеш пароля");
    }
protected:
    string login_, passwordHash_;
};

// ================= уровень 4: менеджер и администратор =================
class Manager : public Employee {
public:
    using Employee::Employee;
    string typeName() const override { return "MANAGER"; }
    Role role() const override { return Role::Manager; }
    bool canManageCatalog() const override { return false; }
    bool canManageStaff() const override { return false; }
};

class Admin : public Employee {
public:
    using Employee::Employee;
    string typeName() const override { return "ADMIN"; }
    Role role() const override { return Role::Admin; }
    bool canManageCatalog() const override { return true; }
    bool canManageStaff() const override { return true; }
};

// порождающий паттерн «Фабричный метод» для сотрудников
class EmployeeFactory {
public:
    static shared_ptr<Employee> create(Role role, int id, const string& name, const string& phone,
                                            const string& login, const string& hash) {
        if (role == Role::Admin) return make_shared<Admin>(id, name, phone, login, hash);
        return make_shared<Manager>(id, name, phone, login, hash);
    }
    static shared_ptr<Employee> fromLine(const string& line) {
        const auto f = util::split(line, '|');
        util::requireFieldCount(f, 6);
        Role role;
        if (f[0] == "ADMIN") role = Role::Admin;
        else if (f[0] == "MANAGER") role = Role::Manager;
        else throw ValidationException("неизвестный тип сотрудника: " + f[0]);
        auto e = create(role, util::toInt(f[1], "номер"), f[2], f[3], f[4], f[5]);
        e->validate();
        return e;
    }
};

// ================= транспортные средства =================
class Vehicle : public Entity {
public:
    Vehicle(int id, string brand, string model, int year, double price)
        : Entity(id), brand_(move(brand)), model_(move(model)), year_(year), price_(price) {}

    const string& brand() const { return brand_; }
    const string& model() const { return model_; }
    int year() const { return year_; }
    double price() const { return price_; }
    void setBrand(const string& v) { util::requireNonEmpty(v, "марка"); brand_ = util::sanitize(v); }
    void setModel(const string& v) { util::requireNonEmpty(v, "модель"); model_ = util::sanitize(v); }
    void setYear(int y) { checkYear(y); year_ = y; }
    void setPrice(double p) { checkPrice(p); price_ = p; }

    virtual double discountRate() const = 0;                 // полиморфная скидка
    double finalPrice() const { return price_ * (1.0 - discountRate()); }
    static int minYear() { return 1950; }

    void validate() const override {
        util::requireNonEmpty(brand_, "марка");
        util::requireNonEmpty(model_, "модель");
        checkYear(year_);
        checkPrice(price_);
    }

private:
    static void checkYear(int y) {
        if (y < minYear() || y > util::currentYear() + 1)
            throw ValidationException("год выпуска должен быть в диапазоне " + to_string(minYear()) + ".." +
                                      to_string(util::currentYear() + 1));
    }
    static void checkPrice(double p) {
        if (!(p > 0)) throw ValidationException("цена должна быть положительной");
    }
    string brand_, model_;
    int year_;
    double price_;
};

class Car : public Vehicle {
public:
    Car(int id, string vin, string brand, string model, int year, double price,
        string color, CarStatus status)
        : Vehicle(id, move(brand), move(model), year, price),
          vin_(move(vin)), color_(move(color)), status_(status) {}

    const string& vin() const { return vin_; }
    const string& color() const { return color_; }
    CarStatus status() const { return status_; }
    void setVin(const string& v) {
        const string u = util::toUpperAscii(util::trim(v));
        checkVin(u);
        vin_ = u;
    }
    void setColor(const string& v) { util::requireNonEmpty(v, "цвет"); color_ = util::sanitize(v); }
    void setStatus(CarStatus s) { status_ = s; }

    static bool isValidVin(const string& v) {
        if (v.size() != 17) return false;
        for (char c : v) {
            if (!isalnum(static_cast<unsigned char>(c))) return false;
            if (c == 'I' || c == 'O' || c == 'Q') return false;
        }
        return true;
    }

    // перегрузка операторов сравнения
    bool operator==(const Car& other) const { return vin_ == other.vin_; }
    bool operator<(const Car& other) const { return price() < other.price(); }

    virtual string kindRu() const = 0;
    virtual string extraFields() const = 0;
    virtual string extraInfo() const = 0;

    void validate() const override {
        Vehicle::validate();
        checkVin(vin_);
        util::requireNonEmpty(color_, "цвет");
    }
    string serialize() const override {
        return typeName() + "|" + to_string(id()) + "|" + vin_ + "|" + brand() + "|" + model() + "|" +
               to_string(year()) + "|" + util::money(price()) + "|" + color_ + "|" +
               to_string(static_cast<int>(status_)) + "|" + extraFields();
    }
    void print(ostream& os) const override {
        os << util::pad(to_string(id()), 5) << util::pad(kindRu(), 11) << util::pad(brand(), 11)
           << util::pad(model(), 12) << util::pad(to_string(year()), 6) << util::pad(util::money(price()), 12)
           << util::pad(toRu(status_), 15) << extraInfo();
    }
    static string header() {
        return util::pad("№", 5) + util::pad("Тип", 11) + util::pad("Марка", 11) + util::pad("Модель", 12) +
               util::pad("Год", 6) + util::pad("Цена, руб.", 12) + util::pad("Статус", 15) + "Дополнительно";
    }

private:
    static void checkVin(const string& v) {
        if (!isValidVin(v)) throw ValidationException("VIN: 17 латинских букв и цифр (без I, O, Q)");
    }
    string vin_, color_;
    CarStatus status_;
};

// ================= уровень 4: новый автомобиль / с пробегом =================
class NewCar : public Car {
public:
    NewCar() : Car(0, "", "", "", 0, 0.0, "", CarStatus::Available), warranty_(0) {}
    NewCar(int id, string vin, string brand, string model, int year, double price,
           string color, CarStatus status, int warrantyMonths)
        : Car(id, move(vin), move(brand), move(model), year, price, move(color), status),
          warranty_(warrantyMonths) {}

    int warrantyMonths() const { return warranty_; }
    void setWarrantyMonths(int m) { checkWarranty(m); warranty_ = m; }

    double discountRate() const override { return 0.0; }
    string typeName() const override { return "NEW"; }
    string kindRu() const override { return "новый"; }
    string extraFields() const override { return to_string(warranty_); }
    string extraInfo() const override { return "гарантия " + to_string(warranty_) + " мес."; }
    void validate() const override { Car::validate(); checkWarranty(warranty_); }

private:
    static void checkWarranty(int m) {
        if (m < 0 || m > 120) throw ValidationException("гарантия: от 0 до 120 месяцев");
    }
    int warranty_;
};

class UsedCar : public Car {
public:
    UsedCar() : Car(0, "", "", "", 0, 0.0, "", CarStatus::Available), mileage_(0), owners_(1) {}
    UsedCar(int id, string vin, string brand, string model, int year, double price,
            string color, CarStatus status, int mileage, int owners)
        : Car(id, move(vin), move(brand), move(model), year, price, move(color), status),
          mileage_(mileage), owners_(owners) {}

    int mileage() const { return mileage_; }
    int owners() const { return owners_; }
    void setMileage(int km) { checkMileage(km); mileage_ = km; }
    void setOwners(int n) { checkOwners(n); owners_ = n; }

    // переопределение: скидка зависит от пробега
    double discountRate() const override { return mileage_ > 100000 ? 0.10 : 0.05; }
    string typeName() const override { return "USED"; }
    string kindRu() const override { return "с пробегом"; }
    string extraFields() const override { return to_string(mileage_) + "|" + to_string(owners_); }
    string extraInfo() const override {
        return "пробег " + to_string(mileage_) + " км, влад.: " + to_string(owners_);
    }
    void validate() const override { Car::validate(); checkMileage(mileage_); checkOwners(owners_); }

private:
    static void checkMileage(int km) {
        if (km < 0) throw ValidationException("пробег не может быть отрицательным");
    }
    static void checkOwners(int n) {
        if (n < 1 || n > 20) throw ValidationException("число владельцев: от 1 до 20");
    }
    int mileage_, owners_;
};

// порождающий паттерн «Фабричный метод» для автомобилей
class CarFactory {
public:
    static shared_ptr<Car> createEmpty(int kind) {
        if (kind == 1) return make_shared<NewCar>();
        return make_shared<UsedCar>();
    }
    static shared_ptr<Car> fromLine(const string& line) {
        const auto f = util::split(line, '|');
        if (f.empty()) throw ValidationException("пустая запись");
        shared_ptr<Car> car;
        if (f[0] == "NEW" || f[0] == "USED") {
            util::requireFieldCount(f, f[0] == "NEW" ? 10 : 11);
            const int id = util::toInt(f[1], "номер");
            const int year = util::toInt(f[5], "год");
            const double price = util::toDouble(f[6], "цена");
            const auto status = enumFromInt<CarStatus>(util::toInt(f[8], "статус"), 2, "статус");
            if (f[0] == "NEW")
                car = make_shared<NewCar>(id, f[2], f[3], f[4], year, price, f[7], status,
                                               util::toInt(f[9], "гарантия"));
            else
                car = make_shared<UsedCar>(id, f[2], f[3], f[4], year, price, f[7], status,
                                                util::toInt(f[9], "пробег"), util::toInt(f[10], "владельцы"));
        } else {
            throw ValidationException("неизвестный тип автомобиля: " + f[0]);
        }
        car->validate();
        return car;
    }
};

// ================= сделка =================
class Sale : public Entity {
public:
    Sale(int id, int carId, int clientId, int employeeId, string date, double finalPrice, PaymentType pay)
        : Entity(id), carId_(carId), clientId_(clientId), employeeId_(employeeId),
          date_(move(date)), finalPrice_(finalPrice), payment_(pay) {}

    int carId() const { return carId_; }
    int clientId() const { return clientId_; }
    int employeeId() const { return employeeId_; }
    const string& date() const { return date_; }
    double finalPrice() const { return finalPrice_; }
    PaymentType payment() const { return payment_; }

    string typeName() const override { return "SALE"; }
    string serialize() const override {
        return typeName() + "|" + to_string(id()) + "|" + to_string(carId_) + "|" +
               to_string(clientId_) + "|" + to_string(employeeId_) + "|" + date_ + "|" +
               util::money(finalPrice_) + "|" + to_string(static_cast<int>(payment_));
    }
    void print(ostream& os) const override {
        os << util::pad(to_string(id()), 5) << util::pad(date_, 12) << util::pad("авто №" + to_string(carId_), 10)
           << util::pad("клиент №" + to_string(clientId_), 12) << util::pad(util::money(finalPrice_), 14)
           << toRu(payment_);
    }
    void validate() const override {
        if (!util::isDate(date_)) throw ValidationException("некорректная дата сделки");
        if (!(finalPrice_ > 0)) throw ValidationException("стоимость сделки должна быть положительной");
    }
    static shared_ptr<Sale> fromLine(const string& line) {
        const auto f = util::split(line, '|');
        util::requireFieldCount(f, 8);
        if (f[0] != "SALE") throw ValidationException("ожидалась запись сделки");
        auto s = make_shared<Sale>(util::toInt(f[1], "номер"), util::toInt(f[2], "авто"), util::toInt(f[3], "клиент"),
                                        util::toInt(f[4], "сотрудник"), f[5], util::toDouble(f[6], "стоимость"),
                                        enumFromInt<PaymentType>(util::toInt(f[7], "оплата"), 2, "оплата"));
        s->validate();
        return s;
    }

private:
    int carId_, clientId_, employeeId_;
    string date_;
    double finalPrice_;
    PaymentType payment_;
};

}  // namespace salon::models
