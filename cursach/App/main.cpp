// main.cpp - консольный интерфейс приложения «Автосалон»
#ifdef _WIN32
#define NOMINMAX      // запрет макросов min/max из windows.h
#include <windows.h>  // подключается первым, до using namespace std
#endif
#include <functional>
#include <limits>
#include "services.hpp"

using namespace std;

namespace salon::ui {

using namespace salon::models;
using services::AuthService;
using services::SalonService;

struct MenuItem {
    string title;
    function<void()> action;
};

// шаблонная функция: повторяет ввод, пока setter не примет значение
template <typename Setter>
void askUntilValid(const string& prompt, Setter setter) {
    for (;;) {
        const string s = util::readLine(prompt);
        try {
            setter(s);
            return;
        } catch (const ValidationException& e) {
            cout << "Ошибка: " << e.what() << "\n";
        }
    }
}

class App {
public:
    int run() {
        try {
            svc_.load();
            if (svc_.defaultAdminCreated())
                cout << "Создана учётная запись по умолчанию: admin / admin123 (смените пароль!)\n";
            if (!authorize()) return 1;
            mainMenu();
            AuthService::instance().logout();
            cout << "До свидания!\n";
            return 0;
        } catch (const InputAbortedException&) {
            cout << "\nВвод завершён. Выход из программы.\n";
            return 0;
        } catch (const AppException& e) {
            cerr << "Критическая ошибка: " << e.what() << "\n";
            return 2;
        }
    }

private:
    SalonService svc_;

    static int readId(const string& prompt) { return util::readInt(prompt, 1, numeric_limits<int>::max()); }

    void runMenu(const string& title, const vector<MenuItem>& items, const string& exitTitle) {
        for (;;) {
            cout << "\n=== " << title << " ===\n";
            for (size_t i = 0; i < items.size(); ++i) cout << i + 1 << ". " << items[i].title << "\n";
            cout << "0. " << exitTitle << "\n";
            const int c = util::readInt("Выберите пункт: ", 0, static_cast<int>(items.size()));
            if (c == 0) return;
            try {
                items[static_cast<size_t>(c - 1)].action();
            } catch (const InputAbortedException&) {
                throw;
            } catch (const AppException& e) {
                cout << "Ошибка: " << e.what() << "\n";
            } catch (const exception& e) {
                cout << "Непредвиденная ошибка: " << e.what() << "\n";
            }
        }
    }

    bool authorize() {
        for (int attempt = 1; attempt <= 3; ++attempt) {
            const string login = util::readLine("Логин: ");
            const string password = util::readPassword("Пароль: ");
            try {
                AuthService::instance().login(svc_.staff(), login, password);
                cout << "Добро пожаловать, " << AuthService::instance().current().fullName() << "!\n";
                return true;
            } catch (const AuthException& e) {
                cout << "Ошибка: " << e.what() << " (попытка " << attempt << " из 3)\n";
            }
        }
        cout << "Доступ закрыт.\n";
        return false;
    }

    void mainMenu() {
        const Employee& user = AuthService::instance().current();
        vector<MenuItem> items = {{"Автомобили", [this] { carsMenu(); }},
                                       {"Клиенты", [this] { clientsMenu(); }},
                                       {"Сделки и отчёты", [this] { salesMenu(); }},
                                       {"Сменить свой пароль", [this] { changeOwnPassword(); }}};
        if (user.canManageStaff()) items.push_back({"Сотрудники", [this] { staffMenu(); }});
        runMenu("Главное меню: " + user.fullName() + " (" + toRu(user.role()) + ")", items, "Выход");
    }

    // ---------- автомобили ----------
    static void printCars(const vector<shared_ptr<Car>>& v) {
        if (v.empty()) { cout << "Ничего не найдено.\n"; return; }
        cout << Car::header() << "\n";
        for (const auto& c : v) cout << *c << "\n";
        cout << "Всего: " << v.size() << "\n";
    }

    void carsMenu() {
        vector<MenuItem> items = {
            {"Просмотр всех автомобилей", [this] { printCars(svc_.cars().all()); }},
            {"Поиск по VIN, марке, модели, цвету", [this] { printCars(svc_.searchCars(util::readLine("Текст для поиска: "))); }},
            {"Поиск по диапазону цены", [this] { searchByPrice(); }},
            {"Фильтр по статусу", [this] { filterByStatus(); }},
            {"Сортировка", [this] { sortCars(); }}};
        if (AuthService::instance().current().canManageCatalog()) {
            items.push_back({"Добавить автомобиль", [this] { addCar(); }});
            items.push_back({"Изменить цену, статус или цвет", [this] { editCar(); }});
            items.push_back({"Удалить автомобиль", [this] { svc_.removeCar(readId("Номер автомобиля: ")); cout << "Удалено.\n"; }});
        }
        runMenu("Автомобили", items, "Назад");
    }

    void searchByPrice() {
        double lo = 0, hi = 0;
        askUntilValid("Цена от: ", [&](const string& s) { lo = util::toDouble(s, "цена от"); });
        askUntilValid("Цена до: ", [&](const string& s) { hi = util::toDouble(s, "цена до"); });
        printCars(svc_.searchCars(lo, hi));
    }
    void filterByStatus() {
        const int s = util::readInt("Статус (1 - в наличии, 2 - зарезервирован, 3 - продан): ", 1, 3);
        printCars(svc_.filterCars(static_cast<CarStatus>(s - 1)));
    }
    void sortCars() {
        const int k = util::readInt("Сортировать: 1 - по цене, 2 - по году, 3 - по марке: ", 1, 3);
        const int d = util::readInt("Порядок: 1 - по возрастанию, 2 - по убыванию: ", 1, 2);
        const auto strategy = services::makeSortStrategy(k);
        cout << "Сортировка " << strategy->name() << "\n";
        printCars(svc_.sortedCars(*strategy, d == 1));
    }
    void addCar() {
        const int kind = util::readInt("Тип автомобиля (1 - новый, 2 - с пробегом): ", 1, 2);
        const auto car = CarFactory::createEmpty(kind);
        askUntilValid("VIN (17 символов): ", [&](const string& s) { car->setVin(s); });
        askUntilValid("Марка: ", [&](const string& s) { car->setBrand(s); });
        askUntilValid("Модель: ", [&](const string& s) { car->setModel(s); });
        askUntilValid("Год выпуска: ", [&](const string& s) { car->setYear(util::toInt(s, "год выпуска")); });
        askUntilValid("Цена, руб.: ", [&](const string& s) { car->setPrice(util::toDouble(s, "цена")); });
        askUntilValid("Цвет: ", [&](const string& s) { car->setColor(s); });
        if (const auto n = dynamic_pointer_cast<NewCar>(car)) {
            askUntilValid("Гарантия, мес.: ", [&](const string& s) { n->setWarrantyMonths(util::toInt(s, "гарантия")); });
        } else if (const auto u = dynamic_pointer_cast<UsedCar>(car)) {
            askUntilValid("Пробег, км: ", [&](const string& s) { u->setMileage(util::toInt(s, "пробег")); });
            askUntilValid("Число владельцев: ", [&](const string& s) { u->setOwners(util::toInt(s, "владельцы")); });
        }
        svc_.addCar(car);
        cout << "Автомобиль добавлен, номер " << car->id() << ".\n";
    }
    void editCar() {
        const auto car = svc_.editableCar(readId("Номер автомобиля: "));
        const int f = util::readInt("Что изменить: 1 - цену, 2 - статус, 3 - цвет: ", 1, 3);
        if (f == 2) {  // «продан» ставится только при оформлении продажи
            const int st = util::readInt("Статус (1 - в наличии, 2 - зарезервирован): ", 1, 2);
            svc_.setCarStatus(car->id(), static_cast<CarStatus>(st - 1));
            cout << "Изменения сохранены.\n";
            return;
        }
        if (f == 1) askUntilValid("Новая цена: ", [&](const string& s) { car->setPrice(util::toDouble(s, "цена")); });
        else askUntilValid("Новый цвет: ", [&](const string& s) { car->setColor(s); });
        svc_.cars().save();
        cout << "Изменения сохранены.\n";
    }

    // ---------- клиенты ----------
    static void printClients(const vector<shared_ptr<Client>>& v) {
        if (v.empty()) { cout << "Ничего не найдено.\n"; return; }
        cout << util::pad("№", 5) << util::pad("ФИО", 30) << util::pad("Телефон", 19) << "E-mail\n";
        for (const auto& c : v) cout << *c << "\n";
        cout << "Всего: " << v.size() << "\n";
    }
    void clientsMenu() {
        runMenu("Клиенты",
                {{"Просмотр клиентов", [this] { printClients(svc_.clients().all()); }},
                 {"Поиск клиента", [this] { printClients(svc_.searchClients(util::readLine("Текст для поиска: "))); }},
                 {"Добавить клиента", [this] {
                      auto c = make_shared<Client>();
                      cin >> *c;  // перегруженный оператор ввода
                      svc_.addClient(c);
                      cout << "Клиент добавлен, номер " << c->id() << ".\n";
                  }},
                 {"Изменить телефон или e-mail", [this] { editClient(); }},
                 {"Удалить клиента", [this] { svc_.removeClient(readId("Номер клиента: ")); cout << "Удалено.\n"; }}},
                "Назад");
    }
    void editClient() {
        const auto c = svc_.clients().find(readId("Номер клиента: "));
        if (util::readInt("Что изменить: 1 - телефон, 2 - e-mail: ", 1, 2) == 1)
            askUntilValid("Новый телефон: ", [&](const string& s) { c->setPhone(s); });
        else
            askUntilValid("Новый e-mail: ", [&](const string& s) { c->setEmail(s); });
        svc_.clients().save();
        cout << "Изменения сохранены.\n";
    }

    // ---------- сделки и отчёты ----------
    void salesMenu() {
        runMenu("Сделки и отчёты",
                {{"Оформить продажу (заказ-наряд)", [this] { sell(); }},
                 {"Список сделок", [this] { listSales(); }},
                 {"Показать заказ-наряд по номеру сделки", [this] {
                      svc_.printReceipt(cout, *svc_.sales().find(readId("Номер сделки: ")));
                  }},
                 {"Отчёт о продажах за период", [this] { report(); }}},
                "Назад");
    }
    void sell() {
        printCars(svc_.filterCars(CarStatus::Available));
        const int carId = readId("Номер автомобиля: ");
        printClients(svc_.clients().all());
        const int clientId = readId("Номер клиента: ");
        const int pay = util::readInt("Оплата (1 - наличные, 2 - карта, 3 - кредит): ", 1, 3);
        const auto sale = svc_.sellCar(carId, clientId, static_cast<PaymentType>(pay - 1), AuthService::instance().current());
        svc_.printReceipt(cout, *sale);
        cout << "Заказ-наряд сохранён в файл " << svc_.saveReceipt(*sale) << "\n";
    }
    void listSales() {
        if (svc_.sales().size() == 0) { cout << "Сделок пока нет.\n"; return; }
        cout << util::pad("№", 5) << util::pad("Дата", 12) << util::pad("Авто", 10) << util::pad("Клиент", 12)
                  << util::pad("Сумма, руб.", 14) << "Оплата\n";
        for (const auto& s : svc_.sales().all()) cout << *s << "\n";
    }
    void report() {
        const string from = util::readLine("Начало периода (ГГГГ-ММ-ДД): ");
        const string to = util::readLine("Конец периода (ГГГГ-ММ-ДД): ");
        const auto r = svc_.makeReport(from, to);
        cout << r;
        const string path = "reports/report_" + from + "_" + to + ".txt";
        error_code ec;
        filesystem::create_directories("reports", ec);
        ofstream out(path, ios::trunc);
        if (!out.is_open()) throw FileException("не удалось создать файл " + path);
        out << r;
        out.flush();
        if (!out) throw FileException("ошибка записи в файл " + path);
        cout << "Отчёт сохранён в файл " << path << "\n";
    }

    // ---------- сотрудники ----------
    void changeOwnPassword() {
        svc_.changePassword(AuthService::instance().current().id(), util::readPassword("Новый пароль (не менее 6 символов): "));
        cout << "Пароль изменён.\n";
    }
    void staffMenu() {
        runMenu("Сотрудники",
                {{"Просмотр сотрудников", [this] {
                      cout << util::pad("№", 5) << util::pad("ФИО", 30) << util::pad("Телефон", 19) << util::pad("Логин", 14) << "Роль\n";
                      for (const auto& e : svc_.staff().all()) cout << *e << "\n";
                  }},
                 {"Добавить сотрудника", [this] { addEmployee(); }},
                 {"Удалить сотрудника", [this] {
                      svc_.removeEmployee(readId("Номер сотрудника: "), AuthService::instance().current().id());
                      cout << "Удалено.\n";
                  }}},
                "Назад");
    }
    void addEmployee() {
        const Role role = util::readInt("Роль (1 - администратор, 2 - менеджер): ", 1, 2) == 1 ? Role::Admin : Role::Manager;
        const string name = util::readLine("ФИО: ");
        const string phone = util::readLine("Телефон: ");
        const string login = util::readLine("Логин: ");
        const string pwd = util::readPassword("Пароль (не менее 6 символов): ");
        svc_.addEmployee(role, name, phone, login, pwd);
        cout << "Сотрудник добавлен.\n";
    }
};

}  // namespace salon::ui

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    salon::ui::App app;
    return app.run();
}
