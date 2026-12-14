// BUS RESERVATION SYSTEM (Easy Version)
// OOP: Class/Object, Encapsulation, Inheritance, Polymorphism, Composition
// Admin login: username = admin, password = admin123

#include <iostream>
#include <fstream>
#include <string>
#include <cstdlib>   // exit()
using namespace std;

const int MAX_USERS = 50;
const int MAX_ROUTES = 20;
const int MAX_BOOKINGS = 200;
const int SEATS = 10;
const int MAX_HISTORY = 20;

// ================= INPUT FUNCTIONS =================
string readText(string msg) {
    string text;
    do {
        cout << msg;
        if (!getline(cin, text)) exit(0);
    } while (text == "");              // khali input dobara poocho
    return text;
}

int readNumber(string msg, int low, int high) {
    int num;
    while (true) {
        cout << msg;
        cin >> num;
        if (cin.eof()) exit(0);
        bool ok = !cin.fail() && num >= low && num <= high;
        cin.clear();                   // ghalat input ka error khatam
        cin.ignore(1000, '\n');        // baqi line saaf
        if (ok) return num;
        cout << "Invalid! Enter " << low << " to " << high << endl;
    }
}

// ================= WALLET =================
class Wallet {
private:
    int balance;
    string history[MAX_HISTORY];
    int amounts[MAX_HISTORY];
    int count;

public:
    Wallet() { balance = 0; count = 0; }

    int getBalance() { return balance; }

    // amount plus ho to paise aaye, minus ho to paise gaye
    void addTransaction(string type, int amount) {
        if (count == MAX_HISTORY) {    // jagah full: sab se purani hatao
            for (int i = 0; i < count - 1; i++) {
                history[i] = history[i + 1];
                amounts[i] = amounts[i + 1];
            }
            count--;
        }
        history[count] = type;
        amounts[count] = amount;
        count++;
        balance = balance + amount;
    }

    void showHistory() {
        if (count == 0) cout << "No transactions yet." << endl;
        for (int i = 0; i < count; i++)
            cout << history[i] << " : Rs. " << amounts[i] << endl;
    }

    void save(ofstream &file) {
        file << balance << endl << count << endl;
        for (int i = 0; i < count; i++)
            file << history[i] << endl << amounts[i] << endl;
    }

    void load(ifstream &file) {
        file >> balance >> count;
        file.ignore();
        for (int i = 0; i < count; i++) {
            getline(file, history[i]);
            file >> amounts[i];
            file.ignore();
        }
    }
};

// ================= ACCOUNT (Base class) =================
class Account {
protected:
    string username;
    string password;

public:
    void setLogin(string u, string p) { username = u; password = p; }
    string getUsername() { return username; }
    bool checkPassword(string p) { return p == password; }

    virtual void showMenu() = 0;       // pure virtual function
};

// ================= USER (Inheritance) =================
class User : public Account {
private:
    string fullName;
    string phone;

public:
    Wallet wallet;                     // Composition: User has a Wallet

    void setInfo(string n, string ph) { fullName = n; phone = ph; }
    string getName() { return fullName; }
    string getPhone() { return phone; }

    void showMenu() {                  // Polymorphism
        cout << "\n===== PASSENGER MENU =====" << endl;
        cout << "Welcome " << fullName << " | Balance: Rs. " << wallet.getBalance() << endl;
        cout << "1. View routes\n2. View seats\n3. Buy ticket\n4. My bookings\n";
        cout << "5. Cancel booking\n6. Add money\n7. Transaction history\n8. Rules\n0. Logout\n";
    }

    void save(ofstream &file) {
        file << username << endl << password << endl << fullName << endl << phone << endl;
        wallet.save(file);
    }

    void load(ifstream &file) {
        getline(file, username);
        getline(file, password);
        getline(file, fullName);
        getline(file, phone);
        wallet.load(file);
    }
};

// ================= ADMIN (Inheritance) =================
class Admin : public Account {
public:
    Admin() { setLogin("admin", "admin123"); }

    void showMenu() {                  // Polymorphism
        cout << "\n===== ADMIN PANEL =====" << endl;
        cout << "1. All bookings\n2. Occupancy and revenue\n3. Add route\n";
        cout << "4. All passengers\n0. Logout\n";
    }
};

// ================= BUS (one bus = one route) =================
class Bus {
private:
    string from, to, time;
    int fare;
    bool seats[SEATS];                 // true = booked

public:
    Bus() {
        fare = 0;
        for (int i = 0; i < SEATS; i++) seats[i] = false;
    }

    void setRoute(string f, string t, string tm, int fr) {
        from = f; to = t; time = tm; fare = fr;
    }

    int getFare() { return fare; }
    bool isBooked(int seatNo) { return seats[seatNo - 1]; }
    void bookSeat(int seatNo) { seats[seatNo - 1] = true; }
    void freeSeat(int seatNo) { seats[seatNo - 1] = false; }

    int bookedCount() {
        int total = 0;
        for (int i = 0; i < SEATS; i++)
            if (seats[i]) total++;
        return total;
    }

    void showRoute() {
        cout << from << " to " << to << " | Time: " << time << " | Fare: Rs. " << fare
             << " | Free seats: " << SEATS - bookedCount() << endl;
    }

    void showSeats() {
        for (int i = 1; i <= SEATS; i++)
            cout << "Seat " << i << " : " << (isBooked(i) ? "Booked" : "Available") << endl;
    }

    void save(ofstream &file) {
        file << from << endl << to << endl << time << endl << fare << endl;
    }

    void load(ifstream &file) {
        getline(file, from);
        getline(file, to);
        getline(file, time);
        file >> fare;
        file.ignore();
    }
};

// ================= BOOKING =================
class Booking {
public:
    int id, routeNo, seatNo, fare;
    string username, passenger;
    bool active;                       // false = cancelled

    void show() {
        cout << "Booking #" << id << " | " << passenger << " | Route " << routeNo
             << " | Seat " << seatNo << " | Rs. " << fare
             << " | " << (active ? "Confirmed" : "Cancelled") << endl;
    }

    void save(ofstream &file) {
        file << id << ' ' << routeNo << ' ' << seatNo << ' ' << fare << ' ' << active << endl;
        file << username << endl << passenger << endl;
    }

    void load(ifstream &file) {
        file >> id >> routeNo >> seatNo >> fare >> active;
        file.ignore();
        getline(file, username);
        getline(file, passenger);
    }
};

// ================= MAIN SYSTEM =================
class BusSystem {
private:
    User users[MAX_USERS];
    Bus buses[MAX_ROUTES];
    Booking bookings[MAX_BOOKINGS];
    Admin admin;
    int userCount, busCount, bookingCount;

    // ---------- File handling ----------
    void saveData() {
        ofstream u("easy_users.txt");
        u << userCount << endl;
        for (int i = 0; i < userCount; i++) users[i].save(u);

        ofstream r("easy_routes.txt");
        r << busCount << endl;
        for (int i = 0; i < busCount; i++) buses[i].save(r);

        ofstream b("easy_bookings.txt");
        b << bookingCount << endl;
        for (int i = 0; i < bookingCount; i++) bookings[i].save(b);
    }

    void loadData() {
        ifstream u("easy_users.txt");
        if (u >> userCount) {
            u.ignore();
            for (int i = 0; i < userCount; i++) users[i].load(u);
        } else userCount = 0;

        ifstream r("easy_routes.txt");
        if (r >> busCount) {
            r.ignore();
            for (int i = 0; i < busCount; i++) buses[i].load(r);
        } else {                       // pehli dafa: default routes
            busCount = 4;
            buses[0].setRoute("Lahore", "Islamabad", "09:00", 1800);
            buses[1].setRoute("Lahore", "Karachi", "18:00", 5500);
            buses[2].setRoute("Faisalabad", "Multan", "11:30", 1500);
            buses[3].setRoute("Rawalpindi", "Murree", "14:00", 700);
        }

        ifstream b("easy_bookings.txt");
        if (b >> bookingCount) {
            b.ignore();
            for (int i = 0; i < bookingCount; i++) {
                bookings[i].load(b);
                if (bookings[i].active)    // booked seats dobara mark karo
                    buses[bookings[i].routeNo - 1].bookSeat(bookings[i].seatNo);
            }
        } else bookingCount = 0;
    }

    int findUser(string name) {
        for (int i = 0; i < userCount; i++)
            if (users[i].getUsername() == name) return i;
        return -1;                     // nahi mila
    }

    // ---------- Common ----------
    void showRoutes() {
        cout << "\n--- ROUTES ---" << endl;
        for (int i = 0; i < busCount; i++) {
            cout << i + 1 << ". ";
            buses[i].showRoute();
        }
    }

    void showRules() {
        cout << "\n--- RULES ---" << endl;
        cout << "1. Ticket is paid from wallet only.\n";
        cout << "2. Cancel booking: 80% refund to wallet.\n";
        cout << "3. Each bus has 10 seats.\n";
        cout << "4. Reach the terminal 30 minutes before departure.\n";
    }

    // ---------- Register ----------
    void registerUser() {
        if (userCount == MAX_USERS) { cout << "User limit full." << endl; return; }
        string name = readText("Username: ");
        if (name == "admin" || findUser(name) != -1) {
            cout << "Username already taken." << endl;
            return;
        }
        string pass = readText("Password (min 4): ");
        if (pass.length() < 4) { cout << "Password too short." << endl; return; }
        string full = readText("Full name: ");
        string phone = readText("Phone: ");

        users[userCount].setLogin(name, pass);
        users[userCount].setInfo(full, phone);
        userCount++;
        saveData();
        cout << "Registration successful!" << endl;
    }

    // ---------- Passenger ----------
    void buyTicket(User &user) {
        if (bookingCount == MAX_BOOKINGS) { cout << "Booking limit full." << endl; return; }
        showRoutes();
        int route = readNumber("Route number (0 = back): ", 0, busCount);
        if (route == 0) return;
        Bus &bus = buses[route - 1];

        bus.showSeats();
        int seat = readNumber("Seat number (0 = back): ", 0, SEATS);
        if (seat == 0) return;
        if (bus.isBooked(seat)) { cout << "Seat already booked." << endl; return; }
        if (user.wallet.getBalance() < bus.getFare()) {
            cout << "Not enough balance. Add money first." << endl;
            return;
        }

        Booking &b = bookings[bookingCount];
        b.passenger = readText("Passenger name: ");
        b.id = bookingCount + 1;
        b.routeNo = route;
        b.seatNo = seat;
        b.fare = bus.getFare();
        b.username = user.getUsername();
        b.active = true;
        bookingCount++;

        bus.bookSeat(seat);
        user.wallet.addTransaction("Ticket", -b.fare);
        saveData();
        cout << "Ticket booked!" << endl;
        b.show();
    }

    bool myBookings(User &user) {
        bool found = false;
        for (int i = 0; i < bookingCount; i++)
            if (bookings[i].username == user.getUsername()) {
                bookings[i].show();
                found = true;
            }
        if (!found) cout << "No bookings." << endl;
        return found;
    }

    void cancelBooking(User &user) {
        if (!myBookings(user)) return;
        int id = readNumber("Booking ID to cancel (0 = back): ", 0, bookingCount);
        if (id == 0) return;

        Booking &b = bookings[id - 1];
        if (b.username != user.getUsername() || !b.active) {
            cout << "You cannot cancel this booking." << endl;
            return;
        }
        int refund = b.fare * 80 / 100;
        b.active = false;
        buses[b.routeNo - 1].freeSeat(b.seatNo);
        user.wallet.addTransaction("Refund", refund);
        saveData();
        cout << "Cancelled. Refund: Rs. " << refund << endl;
    }

    void passengerSession(User &user) {
        while (true) {
            user.showMenu();
            int ch = readNumber("Choose: ", 0, 8);
            if (ch == 0) return;
            else if (ch == 1) showRoutes();
            else if (ch == 2) {
                showRoutes();
                int route = readNumber("Route number (0 = back): ", 0, busCount);
                if (route != 0) buses[route - 1].showSeats();
            }
            else if (ch == 3) buyTicket(user);
            else if (ch == 4) myBookings(user);
            else if (ch == 5) cancelBooking(user);
            else if (ch == 6) {
                int amount = readNumber("Amount (1 to 100000): ", 1, 100000);
                user.wallet.addTransaction("Deposit", amount);
                saveData();
                cout << "Money added." << endl;
            }
            else if (ch == 7) user.wallet.showHistory();
            else showRules();
        }
    }

    // ---------- Admin ----------
    void showRevenue() {
        int total = 0;
        for (int i = 0; i < bookingCount; i++) {
            if (bookings[i].active) total += bookings[i].fare;
            else total += bookings[i].fare * 20 / 100;   // cancellation fee
        }
        for (int i = 0; i < busCount; i++) buses[i].showRoute();
        cout << "Total revenue: Rs. " << total << endl;
    }

    void addRoute() {
        if (busCount == MAX_ROUTES) { cout << "Route limit full." << endl; return; }
        string from = readText("From: ");
        string to = readText("To: ");
        string time = readText("Time: ");
        int fare = readNumber("Fare: ", 1, 100000);
        buses[busCount].setRoute(from, to, time, fare);
        busCount++;
        saveData();
        cout << "Route added." << endl;
    }

    void adminSession() {
        while (true) {
            admin.showMenu();
            int ch = readNumber("Choose: ", 0, 4);
            if (ch == 0) return;
            else if (ch == 1) {
                if (bookingCount == 0) cout << "No bookings." << endl;
                for (int i = 0; i < bookingCount; i++) bookings[i].show();
            }
            else if (ch == 2) showRevenue();
            else if (ch == 3) addRoute();
            else {
                if (userCount == 0) cout << "No passengers." << endl;
                for (int i = 0; i < userCount; i++)
                    cout << users[i].getUsername() << " | " << users[i].getName() << " | "
                         << users[i].getPhone() << endl;
            }
        }
    }

    void login() {
        string name = readText("Username: ");
        string pass = readText("Password: ");

        if (name == admin.getUsername() && admin.checkPassword(pass)) {
            adminSession();
            return;
        }
        int i = findUser(name);
        if (i != -1 && users[i].checkPassword(pass)) passengerSession(users[i]);
        else cout << "Wrong username or password." << endl;
    }

public:
    BusSystem() { loadData(); }

    void run() {
        while (true) {
            cout << "\n===== BUS RESERVATION SYSTEM =====" << endl;
            cout << "1. Login\n2. Register\n3. View routes\n4. Rules\n0. Exit\n";
            int ch = readNumber("Choose: ", 0, 4);
            if (ch == 0) break;
            else if (ch == 1) login();
            else if (ch == 2) registerUser();
            else if (ch == 3) showRoutes();
            else showRules();
        }
        cout << "Goodbye!" << endl;
    }
};

int main() {
    static BusSystem system;   // static: bara object hai
    system.run();
    return 0;
}
