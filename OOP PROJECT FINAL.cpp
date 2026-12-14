/*
 * ============================================================================
 *  BUS RESERVATION SYSTEM  (C++11 - Dev-C++ compatible, Console Application)
 * ============================================================================
 *  Features
 *    - User registration & login (password stored as hash, never plain text)
 *    - Role based access: Passenger and Administrator
 *    - Wallet: add money, balance, transaction history
 *    - Buy ticket (pays from wallet), cancel booking (partial refund)
 *    - 4 routes x 10 seats per bus (from the original project slides)
 *    - Admin panel: all bookings, route occupancy, revenue, add route, users
 *    - File handling: all data is saved to text files and reloaded on start
 *
 *  OOP concepts used
 *    - Encapsulation   : every class keeps its data private/protected
 *    - Abstraction     : Account is an abstract class (pure virtual functions)
 *    - Inheritance     : User and Admin derive from Account
 *    - Polymorphism    : role() / typeCode() resolved at run time
 *    - Composition     : User has-a Wallet, Bus has-a Route and Seats
 *    - Static members  : Booking::nextId_ generates unique booking IDs
 *    - Operator overloading : operator<< prints a Booking as a ticket
 *    - Exception handling   : AppException for all business-rule errors
 *    - Smart pointers + STL : unique_ptr, vector
 *
 *  Dev-C++ :  Tools > Compiler Options > Settings > Code Generation >
 *             Language standard (-std) = "ISO C++11"  (then F11 to compile & run)
 *  g++     :  g++ -std=c++11 -Wall -Wextra -o bus BusReservationSystem_DevCpp.cpp
 *  Default admin account :  username = admin   password = admin123
 * ============================================================================
 */

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// ============================================================================
//  CONFIGURATION
// ============================================================================
namespace Config {
constexpr int    SEATS_PER_BUS = 10;
constexpr double REFUND_RATE   = 0.80;      // 80% refund on cancellation
constexpr double MAX_DEPOSIT   = 100000.0;  // per transaction
constexpr size_t MIN_PASSWORD  = 4;

const std::string USERS_FILE        = "users.txt";
const std::string TRANSACTIONS_FILE = "transactions.txt";
const std::string ROUTES_FILE       = "routes.txt";
const std::string BOOKINGS_FILE     = "bookings.txt";

const std::string DEFAULT_ADMIN_USER = "admin";
const std::string DEFAULT_ADMIN_PASS = "admin123";
}  // namespace Config

// ============================================================================
//  EXCEPTIONS
// ============================================================================
// Thrown for normal rule violations (wrong password, seat taken, ...).
class AppException : public std::runtime_error {
public:
    explicit AppException(const std::string& msg) : std::runtime_error(msg) {}
};

// Thrown when standard input ends (Ctrl+D / Ctrl+Z) so the program can exit.
class InputClosedException : public std::runtime_error {
public:
    InputClosedException() : std::runtime_error("Input stream closed") {}
};

// ============================================================================
//  UTILITIES
// ============================================================================
namespace Util {

// --- C++11 / old MinGW safe replacements for std::to_string, std::stoi, ... ---
template <typename T>
std::string toStr(const T& v) {
    std::ostringstream os;
    os << v;
    return os.str();
}

inline bool tryInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    errno = 0;
    long v = std::strtol(s.c_str(), &end, 10);
    if (*end != '\0' || errno == ERANGE || v > INT_MAX || v < INT_MIN) return false;
    out = static_cast<int>(v);
    return true;
}

inline bool tryDouble(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    errno = 0;
    double v = std::strtod(s.c_str(), &end);
    if (*end != '\0' || errno == ERANGE) return false;
    out = v;
    return true;
}

inline int toInt(const std::string& s) {
    int v = 0;
    if (!tryInt(s, v)) throw std::invalid_argument("bad int");
    return v;
}
inline double toDouble(const std::string& s) {
    double v = 0;
    if (!tryDouble(s, v)) throw std::invalid_argument("bad double");
    return v;
}
inline std::uint64_t toU64(const std::string& s) {
    if (s.empty() || !std::isdigit(static_cast<unsigned char>(s[0]))) throw std::invalid_argument("bad u64");
    char* end = nullptr;
    unsigned long long v = std::strtoull(s.c_str(), &end, 10);
    if (*end != '\0') throw std::invalid_argument("bad u64");
    return static_cast<std::uint64_t>(v);
}

// std::make_unique is C++14; this works in C++11.
template <typename T, typename... Args>
std::unique_ptr<T> makeUnique(Args&&... args) {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

inline std::string now() {
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", std::localtime(&t));
    return buf;
}

inline std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

inline std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> parts;
    std::string item;
    std::stringstream ss(s);
    while (std::getline(ss, item, delim)) parts.push_back(item);
    if (!s.empty() && s.back() == delim) parts.emplace_back();
    return parts;
}

inline std::string money(double amount) {
    std::ostringstream os;
    os << "Rs. " << std::fixed << std::setprecision(2) << amount;
    return os.str();
}

inline void line(char ch = '=', int n = 62) { std::cout << std::string(n, ch) << '\n'; }

inline void title(const std::string& text) {
    std::cout << '\n';
    line('=');
    std::cout << "  " << text << '\n';
    line('=');
}

inline bool isDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}

}  // namespace Util

// ============================================================================
//  INPUT HELPERS  (validated console input)
// ============================================================================
namespace Input {

inline std::string readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string s;
    if (!std::getline(std::cin, s)) throw InputClosedException();
    return Util::trim(s);
}

// Non-empty text; '|' is reserved as the file delimiter.
inline std::string readText(const std::string& prompt) {
    while (true) {
        std::string s = readLine(prompt);
        if (s.empty())
            std::cout << "  Input cannot be empty.\n";
        else if (s.find('|') != std::string::npos)
            std::cout << "  The '|' character is not allowed.\n";
        else
            return s;
    }
}

inline int readInt(const std::string& prompt, int lo, int hi) {
    while (true) {
        int v = 0;
        if (Util::tryInt(readLine(prompt), v) && v >= lo && v <= hi) return v;
        std::cout << "  Invalid input. Enter a number between " << lo << " and " << hi << ".\n";
    }
}

inline double readDouble(const std::string& prompt, double lo, double hi) {
    while (true) {
        double v = 0;
        if (Util::tryDouble(readLine(prompt), v) && v >= lo && v <= hi) return v;
        std::cout << "  Invalid amount. Enter a value between " << lo << " and " << hi << ".\n";
    }
}

inline bool confirm(const std::string& prompt) {
    while (true) {
        std::string s = readLine(prompt + " (y/n): ");
        if (s == "y" || s == "Y") return true;
        if (s == "n" || s == "N") return false;
        std::cout << "  Please type y or n.\n";
    }
}

}  // namespace Input

// ============================================================================
//  TRANSACTION & WALLET
// ============================================================================
class Transaction {
public:
    Transaction(std::string type, double amount, std::string time = Util::now())
        : type_(std::move(type)), amount_(amount), time_(std::move(time)) {}

    const std::string& type() const { return type_; }
    double amount() const { return amount_; }  // + credit, - debit
    const std::string& time() const { return time_; }

private:
    std::string type_;
    double amount_;
    std::string time_;
};

class Wallet {
public:
    double balance() const { return balance_; }
    const std::vector<Transaction>& history() const { return history_; }

    void deposit(double amount) {
        if (amount <= 0) throw AppException("Deposit amount must be positive.");
        if (amount > Config::MAX_DEPOSIT)
            throw AppException("Maximum deposit per transaction is " + Util::money(Config::MAX_DEPOSIT) + ".");
        balance_ += amount;
        history_.emplace_back("DEPOSIT", amount);
    }

    void pay(double amount, const std::string& reason) {
        if (amount > balance_)
            throw AppException("Insufficient balance. Need " + Util::money(amount) + ", have " +
                               Util::money(balance_) + ".");
        balance_ -= amount;
        history_.emplace_back(reason, -amount);
    }

    void refund(double amount, const std::string& reason) {
        balance_ += amount;
        history_.emplace_back(reason, amount);
    }

    // Used only when loading from file (does not create a new transaction).
    void restoreBalance(double b) { balance_ = b; }
    void restoreTransaction(const Transaction& t) { history_.push_back(t); }

private:
    double balance_ = 0.0;
    std::vector<Transaction> history_;
};

// ============================================================================
//  ACCOUNT HIERARCHY  (abstraction + inheritance + polymorphism)
// ============================================================================
class Account {
public:
    Account(std::string username, std::uint64_t passwordHash)
        : username_(std::move(username)), passwordHash_(passwordHash) {}
    virtual ~Account() = default;

    virtual std::string role() const = 0;
    virtual char typeCode() const = 0;  // used by file storage

    const std::string& username() const { return username_; }
    std::uint64_t passwordHash() const { return passwordHash_; }
    bool authenticate(const std::string& password) const { return hashPassword(password) == passwordHash_; }

    // djb2 hash with a salt. Good enough for a learning project (not production security).
    static std::uint64_t hashPassword(const std::string& password) {
        std::uint64_t h = 5381;
        for (unsigned char c : std::string("BRS#salt") + password) h = ((h << 5) + h) + c;
        return h;
    }

protected:
    std::string username_;
    std::uint64_t passwordHash_;
};

class User : public Account {
public:
    User(std::string username, std::uint64_t hash, std::string fullName, std::string phone)
        : Account(std::move(username), hash), fullName_(std::move(fullName)), phone_(std::move(phone)) {}

    std::string role() const override { return "Passenger"; }
    char typeCode() const override { return 'U'; }

    const std::string& fullName() const { return fullName_; }
    const std::string& phone() const { return phone_; }
    Wallet& wallet() { return wallet_; }
    const Wallet& wallet() const { return wallet_; }

private:
    std::string fullName_;
    std::string phone_;
    Wallet wallet_;  // composition
};

class Admin : public Account {
public:
    Admin(std::string username, std::uint64_t hash) : Account(std::move(username), hash) {}
    std::string role() const override { return "Administrator"; }
    char typeCode() const override { return 'A'; }
};

// ============================================================================
//  ROUTE, SEAT, BUS
// ============================================================================
class Route {
public:
    Route(int id, std::string source, std::string destination, std::string departure, double fare)
        : id_(id), source_(std::move(source)), destination_(std::move(destination)),
          departure_(std::move(departure)), fare_(fare) {}

    int id() const { return id_; }
    const std::string& source() const { return source_; }
    const std::string& destination() const { return destination_; }
    const std::string& departure() const { return departure_; }
    double fare() const { return fare_; }
    std::string label() const { return source_ + " -> " + destination_; }

private:
    int id_;
    std::string source_, destination_, departure_;
    double fare_;
};

class Seat {
public:
    explicit Seat(int number) : number_(number) {}

    int number() const { return number_; }
    bool isBooked() const { return booked_; }
    const std::string& passenger() const { return passenger_; }

    void book(const std::string& passengerName) {
        if (booked_) throw AppException("Seat " + Util::toStr(number_) + " is already booked.");
        booked_ = true;
        passenger_ = passengerName;
    }
    void release() {
        booked_ = false;
        passenger_.clear();
    }

private:
    int number_;
    bool booked_ = false;
    std::string passenger_;
};

class Bus {
public:
    explicit Bus(Route route) : route_(std::move(route)) {
        for (int i = 1; i <= Config::SEATS_PER_BUS; ++i) seats_.emplace_back(i);
    }

    const Route& route() const { return route_; }

    Seat& seat(int number) {
        if (number < 1 || number > static_cast<int>(seats_.size())) throw AppException("Invalid seat number.");
        return seats_[number - 1];
    }
    const Seat& seat(int number) const {
        if (number < 1 || number > static_cast<int>(seats_.size())) throw AppException("Invalid seat number.");
        return seats_[number - 1];
    }

    int totalSeats() const { return static_cast<int>(seats_.size()); }
    int bookedCount() const {
        return static_cast<int>(std::count_if(seats_.begin(), seats_.end(), [](const Seat& s) { return s.isBooked(); }));
    }
    int availableCount() const { return totalSeats() - bookedCount(); }

    void display() const {
        std::cout << "\n  " << route_.label() << "  |  Departs " << route_.departure() << "  |  Fare "
                  << Util::money(route_.fare()) << "\n";
        std::cout << "  Available seats: " << availableCount() << "/" << totalSeats() << "\n";
        Util::line('-');
        for (const Seat& s : seats_) {
            std::cout << "  [" << (s.isBooked() ? 'X' : ' ') << "] Seat " << std::setw(2) << s.number() << " : ";
            if (s.isBooked())
                std::cout << "Booked by " << s.passenger();
            else
                std::cout << "Available";
            std::cout << '\n';
        }
        Util::line('-');
    }

private:
    Route route_;
    std::vector<Seat> seats_;
};

// ============================================================================
//  BOOKING
// ============================================================================
class Booking {
public:
    enum class Status { Confirmed, Cancelled };

    // New booking: ID generated automatically from the static counter.
    Booking(std::string username, int routeId, int seatNo, std::string passenger, double fare)
        : id_(nextId_++), username_(std::move(username)), routeId_(routeId), seatNo_(seatNo),
          passenger_(std::move(passenger)), fare_(fare), status_(Status::Confirmed), time_(Util::now()) {}

    int id() const { return id_; }
    const std::string& username() const { return username_; }
    int routeId() const { return routeId_; }
    int seatNo() const { return seatNo_; }
    const std::string& passenger() const { return passenger_; }
    double fare() const { return fare_; }
    Status status() const { return status_; }
    const std::string& time() const { return time_; }
    bool isConfirmed() const { return status_ == Status::Confirmed; }

    void cancel() { status_ = Status::Cancelled; }

    std::string serialize() const {
        std::ostringstream os;
        os << id_ << '|' << username_ << '|' << routeId_ << '|' << seatNo_ << '|' << passenger_ << '|' << fare_ << '|'
           << (isConfirmed() ? "CONFIRMED" : "CANCELLED") << '|' << time_;
        return os.str();
    }

    static Booking deserialize(const std::string& record) {
        auto f = Util::split(record, '|');
        if (f.size() != 8) throw AppException("Corrupt booking record.");
        Booking b(Util::toInt(f[0]), f[1], Util::toInt(f[2]), Util::toInt(f[3]), f[4], Util::toDouble(f[5]),
                  f[6] == "CONFIRMED" ? Status::Confirmed : Status::Cancelled, f[7]);
        nextId_ = std::max(nextId_, b.id_ + 1);
        return b;
    }

    friend std::ostream& operator<<(std::ostream& os, const Booking& b) {
        os << "  +--------------------------------------------+\n"
           << "  |  BOOKING #" << std::left << std::setw(33) << b.id_ << "|\n"
           << "  |  Passenger : " << std::setw(30) << b.passenger_ << "|\n"
           << "  |  Route ID  : " << std::setw(30) << b.routeId_ << "|\n"
           << "  |  Seat      : " << std::setw(30) << b.seatNo_ << "|\n"
           << "  |  Fare paid : " << std::setw(30) << Util::money(b.fare_) << "|\n"
           << "  |  Status    : " << std::setw(30) << (b.isConfirmed() ? "CONFIRMED" : "CANCELLED") << "|\n"
           << "  |  Booked on : " << std::setw(30) << b.time_ << "|\n"
           << "  +--------------------------------------------+" << std::right;
        return os;
    }

private:
    Booking(int id, std::string username, int routeId, int seatNo, std::string passenger, double fare, Status status,
            std::string time)
        : id_(id), username_(std::move(username)), routeId_(routeId), seatNo_(seatNo), passenger_(std::move(passenger)),
          fare_(fare), status_(status), time_(std::move(time)) {}

    int id_;
    std::string username_;
    int routeId_;
    int seatNo_;
    std::string passenger_;
    double fare_;
    Status status_;
    std::string time_;

    static int nextId_;  // shared by all bookings
};

int Booking::nextId_ = 1;

// ============================================================================
//  REPOSITORY  (file handling)
// ============================================================================
class Repository {
public:
    using AccountList = std::vector<std::unique_ptr<Account>>;

    static void saveAccounts(const AccountList& accounts) {
        std::ofstream users(Config::USERS_FILE), txns(Config::TRANSACTIONS_FILE);
        if (!users || !txns) throw AppException("Could not write account files.");
        for (const auto& a : accounts) {
            if (const User* u = dynamic_cast<const User*>(a.get())) {
                users << 'U' << '|' << u->username() << '|' << u->passwordHash() << '|' << u->fullName() << '|'
                      << u->phone() << '|' << u->wallet().balance() << '\n';
                for (const Transaction& t : u->wallet().history())
                    txns << u->username() << '|' << t.type() << '|' << t.amount() << '|' << t.time() << '\n';
            } else {
                users << 'A' << '|' << a->username() << '|' << a->passwordHash() << '\n';
            }
        }
    }

    static AccountList loadAccounts() {
        AccountList accounts;
        std::ifstream users(Config::USERS_FILE);
        std::string line;
        while (std::getline(users, line)) {
            try {
                auto f = Util::split(line, '|');
                if (f.size() == 3 && f[0] == "A")
                    accounts.push_back(Util::makeUnique<Admin>(f[1], Util::toU64(f[2])));
                else if (f.size() == 6 && f[0] == "U") {
                    auto u = Util::makeUnique<User>(f[1], Util::toU64(f[2]), f[3], f[4]);
                    u->wallet().restoreBalance(Util::toDouble(f[5]));
                    accounts.push_back(std::move(u));
                }
            } catch (const std::exception&) { /* skip corrupt line */ }
        }

        std::ifstream txns(Config::TRANSACTIONS_FILE);
        while (std::getline(txns, line)) {
            try {
                auto f = Util::split(line, '|');
                if (f.size() != 4) continue;
                for (auto& a : accounts)
                    if (a->username() == f[0])
                        if (User* u = dynamic_cast<User*>(a.get()))
                            u->wallet().restoreTransaction(Transaction(f[1], Util::toDouble(f[2]), f[3]));
            } catch (const std::exception&) {}
        }
        return accounts;
    }

    static void saveRoutes(const std::vector<Bus>& buses) {
        std::ofstream out(Config::ROUTES_FILE);
        if (!out) throw AppException("Could not write routes file.");
        for (const Bus& b : buses) {
            const Route& r = b.route();
            out << r.id() << '|' << r.source() << '|' << r.destination() << '|' << r.departure() << '|' << r.fare()
                << '\n';
        }
    }

    static std::vector<Route> loadRoutes() {
        std::vector<Route> routes;
        std::ifstream in(Config::ROUTES_FILE);
        std::string line;
        while (std::getline(in, line)) {
            try {
                auto f = Util::split(line, '|');
                if (f.size() == 5) routes.emplace_back(Util::toInt(f[0]), f[1], f[2], f[3], Util::toDouble(f[4]));
            } catch (const std::exception&) {}
        }
        return routes;
    }

    static void saveBookings(const std::vector<Booking>& bookings) {
        std::ofstream out(Config::BOOKINGS_FILE);
        if (!out) throw AppException("Could not write bookings file.");
        for (const Booking& b : bookings) out << b.serialize() << '\n';
    }

    static std::vector<Booking> loadBookings() {
        std::vector<Booking> bookings;
        std::ifstream in(Config::BOOKINGS_FILE);
        std::string line;
        while (std::getline(in, line)) {
            try {
                bookings.push_back(Booking::deserialize(line));
            } catch (const std::exception&) {}
        }
        return bookings;
    }
};

// ============================================================================
//  RULES & POLICIES  (shown to the passenger as a numbered list)
// ============================================================================
namespace Rules {

inline std::vector<std::string> list() {
    int refundPct = static_cast<int>(Config::REFUND_RATE * 100 + 0.5);
    std::ostringstream a, b, c, d, e;
    a << "Refund policy: only " << refundPct << "% of the fare is refunded when you cancel a booking.";
    b << "The remaining " << (100 - refundPct) << "% is a cancellation fee and is not refundable.";
    c << "Refunds are always returned to your wallet (never in cash).";
    d << "Tickets can only be paid from your wallet. Maximum deposit per transaction is "
      << Util::money(Config::MAX_DEPOSIT) << ".";
    e << "Each bus has " << Config::SEATS_PER_BUS << " seats. One ticket = one seat.";

    std::vector<std::string> r;
    r.push_back(a.str());
    r.push_back(b.str());
    r.push_back(c.str());
    r.push_back(d.str());
    r.push_back("Your wallet must have enough balance before you confirm a purchase.");
    r.push_back(e.str());
    r.push_back("Seats are given on a first-come, first-served basis.");
    r.push_back("Enter the passenger's correct name; it is printed on the ticket.");
    r.push_back("You can only cancel your own active bookings.");
    r.push_back("A cancelled booking cannot be restored. You must buy a new ticket.");
    r.push_back("Please reach the bus terminal at least 30 minutes before departure.");
    r.push_back("Keep your username and password private. You are responsible for your account.");
    return r;
}

inline void show() {
    Util::title("RULES & POLICIES");
    std::vector<std::string> rules = list();
    for (size_t i = 0; i < rules.size(); ++i) std::cout << "  " << (i + 1) << ". " << rules[i] << "\n";
    Util::line('-');
}

}  // namespace Rules

// ============================================================================
//  RESERVATION SYSTEM  (controller: connects everything together)
// ============================================================================
class ReservationSystem {
public:
    ReservationSystem() { loadData(); }

    void run() {
        while (true) {
            Util::title("BUS RESERVATION SYSTEM");
            std::cout << "  1. Login\n  2. Register (new passenger)\n  3. View routes & fares\n  4. Rules & refund policy\n  0. Exit\n";
            Util::line('-');
            switch (Input::readInt("  Choose: ", 0, 4)) {
                case 1: guarded([this] { login(); }); break;
                case 2: guarded([this] { registerUser(); }); break;
                case 3: showRoutes(); break;
                case 4: Rules::show(); break;
                case 0: std::cout << "\n  Thank you for using Bus Reservation System. Goodbye!\n"; return;
            }
        }
    }

private:
    Repository::AccountList accounts_;
    std::vector<Bus> buses_;
    std::vector<Booking> bookings_;

    // ---- infrastructure ----------------------------------------------------
    template <typename Fn>
    static void guarded(Fn action) {
        try {
            action();
        } catch (const AppException& e) {
            std::cout << "\n  [!] " << e.what() << "\n";
        }
    }

    void loadData() {
        accounts_ = Repository::loadAccounts();
        if (!findAccount(Config::DEFAULT_ADMIN_USER))
            accounts_.push_back(Util::makeUnique<Admin>(Config::DEFAULT_ADMIN_USER,
                                                        Account::hashPassword(Config::DEFAULT_ADMIN_PASS)));

        auto routes = Repository::loadRoutes();
        if (routes.empty()) {  // default routes taken from the project slides
            routes = {Route(1, "Lahore", "Islamabad", "09:00", 1800), Route(2, "Lahore", "Karachi", "18:00", 5500),
                      Route(3, "Faisalabad", "Multan", "11:30", 1500), Route(4, "Rawalpindi", "Murree", "14:00", 700)};
        }
        for (const Route& r : routes) buses_.emplace_back(r);

        bookings_ = Repository::loadBookings();
        for (const Booking& b : bookings_)  // rebuild seat state from confirmed bookings
            if (b.isConfirmed()) {
                try {
                    busByRoute(b.routeId()).seat(b.seatNo()).book(b.passenger());
                } catch (const AppException&) {}
            }
        saveAll();
    }

    void saveAll() const {
        Repository::saveAccounts(accounts_);
        Repository::saveRoutes(buses_);
        Repository::saveBookings(bookings_);
    }

    Account* findAccount(const std::string& username) const {
        for (const auto& a : accounts_)
            if (a->username() == username) return a.get();
        return nullptr;
    }

    Bus& busByRoute(int routeId) {
        for (Bus& b : buses_)
            if (b.route().id() == routeId) return b;
        throw AppException("Route not found.");
    }

    // ---- authentication ----------------------------------------------------
    void registerUser() {
        Util::title("REGISTER");
        std::string username = Input::readText("  Username: ");
        if (findAccount(username)) throw AppException("Username already taken.");

        std::string password = Input::readText("  Password (min " + Util::toStr(Config::MIN_PASSWORD) + " chars): ");
        if (password.size() < Config::MIN_PASSWORD) throw AppException("Password too short.");

        std::string fullName = Input::readText("  Full name: ");
        std::string phone;
        while (true) {
            phone = Input::readText("  Phone number (10-15 digits): ");
            if (Util::isDigits(phone) && phone.size() >= 10 && phone.size() <= 15) break;
            std::cout << "  Invalid phone number.\n";
        }

        accounts_.push_back(Util::makeUnique<User>(username, Account::hashPassword(password), fullName, phone));
        saveAll();
        std::cout << "\n  Registration successful! You can now log in.\n";
    }

    void login() {
        Util::title("LOGIN");
        std::string username = Input::readText("  Username: ");
        std::string password = Input::readText("  Password: ");

        Account* acc = findAccount(username);
        if (!acc || !acc->authenticate(password)) throw AppException("Invalid username or password.");

        std::cout << "\n  Welcome, " << acc->username() << " (" << acc->role() << ")\n";
        // Polymorphism: the concrete type decides which menu is shown.
        if (User* u = dynamic_cast<User*>(acc))
            passengerSession(*u);
        else
            adminSession();
    }

    // ---- passenger ---------------------------------------------------------
    void passengerSession(User& user) {
        while (true) {
            Util::title("PASSENGER MENU  -  " + user.fullName());
            std::cout << "  Wallet balance: " << Util::money(user.wallet().balance()) << "\n";
            Util::line('-');
            std::cout << "  1. View routes & fares\n  2. View seats of a route\n  3. Buy ticket\n"
                         "  4. My bookings\n  5. Cancel booking\n  6. Wallet\n  7. Rules & refund policy\n  0. Logout\n";
            Util::line('-');
            int choice = Input::readInt("  Choose: ", 0, 7);
            if (choice == 0) {
                std::cout << "\n  Logged out.\n";
                return;
            }
            guarded([&] {
                switch (choice) {
                    case 1: showRoutes(); break;
                    case 2: selectBus().display(); break;
                    case 3: buyTicket(user); break;
                    case 4: showMyBookings(user); break;
                    case 5: cancelBooking(user); break;
                    case 6: walletMenu(user); break;
                    case 7: Rules::show(); break;
                }
            });
        }
    }

    void showRoutes() const {
        Util::title("AVAILABLE ROUTES");
        std::cout << "  " << std::left << std::setw(4) << "ID" << std::setw(30) << "Route" << std::setw(9) << "Departs"
                  << std::setw(14) << "Fare" << "Free\n";
        Util::line('-');
        for (const Bus& b : buses_) {
            const Route& r = b.route();
            std::cout << "  " << std::setw(4) << r.id() << std::setw(30) << r.label() << std::setw(9) << r.departure()
                      << std::setw(14) << Util::money(r.fare()) << b.availableCount() << "/" << b.totalSeats() << "\n";
        }
        std::cout << std::right;
    }

    Bus& selectBus() {
        showRoutes();
        int maxId = 0;
        for (const Bus& b : buses_) maxId = std::max(maxId, b.route().id());
        int id = Input::readInt("\n  Enter route ID (0 to go back): ", 0, maxId);
        if (id == 0) throw AppException("Cancelled.");
        return busByRoute(id);
    }

    void buyTicket(User& user) {
        Util::title("BUY TICKET");
        Rules::show();
        if (!Input::confirm("  Do you accept these rules")) throw AppException("You must accept the rules to buy a ticket.");
        Bus& bus = selectBus();
        bus.display();
        if (bus.availableCount() == 0) throw AppException("This bus is fully booked.");

        int seatNo = Input::readInt("  Seat number (0 to go back): ", 0, bus.totalSeats());
        if (seatNo == 0) throw AppException("Cancelled.");
        if (bus.seat(seatNo).isBooked()) throw AppException("Seat " + Util::toStr(seatNo) + " is already taken.");

        std::string passenger = Input::readText("  Passenger name: ");
        double fare = bus.route().fare();
        std::cout << "\n  Fare: " << Util::money(fare) << "   |   Wallet: " << Util::money(user.wallet().balance())
                  << "\n";
        if (!Input::confirm("  Confirm purchase")) throw AppException("Purchase cancelled.");

        user.wallet().pay(fare, "TICKET_PURCHASE");  // throws if balance is not enough
        bus.seat(seatNo).book(passenger);
        bookings_.emplace_back(user.username(), bus.route().id(), seatNo, passenger, fare);
        saveAll();

        std::cout << "\n  Ticket purchased successfully!\n" << bookings_.back() << "\n";
    }

    void showMyBookings(const User& user) const {
        Util::title("MY BOOKINGS");
        bool any = false;
        for (const Booking& b : bookings_)
            if (b.username() == user.username()) {
                std::cout << b << "\n";
                any = true;
            }
        if (!any) std::cout << "  You have no bookings yet.\n";
    }

    void cancelBooking(User& user) {
        Util::title("CANCEL BOOKING");
        std::vector<Booking*> active;
        for (Booking& b : bookings_)
            if (b.username() == user.username() && b.isConfirmed()) active.push_back(&b);
        if (active.empty()) throw AppException("You have no active bookings to cancel.");

        for (const Booking* b : active) std::cout << *b << "\n";
        std::cout << "  Refund policy: " << static_cast<int>(Config::REFUND_RATE * 100) << "% of the fare.\n";

        int id = Input::readInt("  Booking ID to cancel (0 to go back): ", 0, 1000000);
        if (id == 0) throw AppException("Cancelled.");

        auto it = std::find_if(active.begin(), active.end(), [id](const Booking* b) { return b->id() == id; });
        if (it == active.end()) throw AppException("No active booking with that ID on your account.");

        Booking& booking = **it;
        double refund = booking.fare() * Config::REFUND_RATE;
        if (!Input::confirm("  Cancel and receive " + Util::money(refund))) throw AppException("Cancellation aborted.");

        busByRoute(booking.routeId()).seat(booking.seatNo()).release();
        booking.cancel();
        user.wallet().refund(refund, "REFUND");
        saveAll();
        std::cout << "\n  Booking #" << id << " cancelled. " << Util::money(refund) << " refunded to your wallet.\n";
    }

    void walletMenu(User& user) {
        while (true) {
            Util::title("WALLET");
            std::cout << "  Balance: " << Util::money(user.wallet().balance()) << "\n";
            Util::line('-');
            std::cout << "  1. Add money\n  2. Transaction history\n  0. Back\n";
            int choice = Input::readInt("  Choose: ", 0, 2);
            if (choice == 0) return;
            if (choice == 1) {
                double amount = Input::readDouble("  Amount to add: ", 0.01, Config::MAX_DEPOSIT);
                user.wallet().deposit(amount);
                saveAll();
                std::cout << "  " << Util::money(amount) << " added. New balance: "
                          << Util::money(user.wallet().balance()) << "\n";
            } else {
                Util::title("TRANSACTION HISTORY");
                const auto& h = user.wallet().history();
                if (h.empty()) std::cout << "  No transactions yet.\n";
                for (const Transaction& t : h)
                    std::cout << "  " << t.time() << "  " << std::left << std::setw(18) << t.type() << std::right
                              << std::setw(14) << Util::money(t.amount()) << "\n";
            }
        }
    }

    // ---- administrator -----------------------------------------------------
    void adminSession() {
        while (true) {
            Util::title("ADMIN PANEL");
            std::cout << "  1. All bookings\n  2. Route occupancy & revenue\n  3. Add new route\n"
                         "  4. Registered passengers\n  0. Logout\n";
            Util::line('-');
            int choice = Input::readInt("  Choose: ", 0, 4);
            if (choice == 0) {
                std::cout << "\n  Logged out.\n";
                return;
            }
            guarded([&] {
                switch (choice) {
                    case 1: adminAllBookings(); break;
                    case 2: adminRevenue(); break;
                    case 3: adminAddRoute(); break;
                    case 4: adminListUsers(); break;
                }
            });
        }
    }

    void adminAllBookings() const {
        Util::title("ALL BOOKINGS");
        if (bookings_.empty()) std::cout << "  No bookings yet.\n";
        for (const Booking& b : bookings_) std::cout << "  (user: " << b.username() << ")\n" << b << "\n";
    }

    void adminRevenue() const {
        Util::title("ROUTE OCCUPANCY & REVENUE");
        double total = 0, fees = 0;
        for (const Bus& bus : buses_) {
            double revenue = 0;
            for (const Booking& b : bookings_)
                if (b.routeId() == bus.route().id() && b.isConfirmed()) revenue += b.fare();
            total += revenue;
            std::cout << "  " << std::left << std::setw(28) << bus.route().label() << std::right << " seats "
                      << std::setw(2) << bus.bookedCount() << "/" << bus.totalSeats() << "   revenue "
                      << Util::money(revenue) << "\n";
        }
        for (const Booking& b : bookings_)
            if (!b.isConfirmed()) fees += b.fare() * (1.0 - Config::REFUND_RATE);
        Util::line('-');
        std::cout << "  Ticket revenue        : " << Util::money(total) << "\n"
                  << "  Cancellation fees kept: " << Util::money(fees) << "\n"
                  << "  TOTAL                 : " << Util::money(total + fees) << "\n";
    }

    void adminAddRoute() {
        Util::title("ADD ROUTE");
        std::string source = Input::readText("  Source city: ");
        std::string destination = Input::readText("  Destination city: ");
        std::string departure = Input::readText("  Departure time (e.g. 15:30): ");
        double fare = Input::readDouble("  Fare: ", 1, 100000);

        int newId = 0;
        for (const Bus& b : buses_) newId = std::max(newId, b.route().id());
        buses_.emplace_back(Route(newId + 1, source, destination, departure, fare));
        saveAll();
        std::cout << "\n  Route #" << newId + 1 << " added.\n";
    }

    void adminListUsers() const {
        Util::title("REGISTERED PASSENGERS");
        int count = 0;
        for (const auto& a : accounts_)
            if (const User* u = dynamic_cast<const User*>(a.get())) {
                std::cout << "  " << std::left << std::setw(16) << u->username() << std::setw(22) << u->fullName()
                          << std::setw(16) << u->phone() << std::right << Util::money(u->wallet().balance()) << "\n";
                ++count;
            }
        if (count == 0) std::cout << "  No passengers registered yet.\n";
    }
};

// ============================================================================
//  MAIN
// ============================================================================
int main() {
    try {
        ReservationSystem system;
        system.run();
        std::cout << "\n  Press Enter to close...";
        std::cin.get();  // keeps the Dev-C++ console window open
    } catch (const InputClosedException&) {
        std::cout << "\n  Input closed. Goodbye!\n";
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
