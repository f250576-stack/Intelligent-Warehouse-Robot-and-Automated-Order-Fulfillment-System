/*
    CL2001 Data Structures Project - INTEGRATED WAREHOUSE MANAGEMENT SYSTEM
    Modules 1-8 in ONE program with ONE shared system state.

    Data files (comma separated, one record per line, header line optional).
    Put them in the folder from which the program is started:
      locations.txt : LocationID,Type(RACK/PACKING/CHARGING),Name
      pathways.txt  : LocationID1,LocationID2,Distance,OPEN_OR_BLOCKED
      products.txt  : ProductID,Name,UnitWeight,ReorderLevel
      racks.txt     : RackID,LocationID
      inventory.txt : ProductID,RackID,TotalQuantity
      robots.txt    : RobotID,Type(PICKER/CARRIER/HEAVYDUTY),LocationID,Battery,Capacity
      chargers.txt  : ChargerID,LocationID,NumberOfSlots
      orders.txt    : OrderID,CustomerID,ProductID,Qty,ProductID,Qty,...   (file order = arrival order)

    Documented rules chosen where DS.docx leaves room:
      - Dijkstra: equal distance -> fewer locations -> smaller ID of the previous location.
      - Rack allocation reference location = robot's current location.
      - Equal-distance packing stations / charging stations -> smaller ID (text comparison).
    No STL containers are used. All structures are manual (new / delete).
*/

#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <iomanip>
#include <cstdlib>
using namespace std;

const int INF = 1000000000;
const int MAX_SLOTS = 10;       // slots of ONE charging station (small bounded data)

// =====================================================================
//  SMALL HELPERS (input, files, ID checks)
// =====================================================================

bool inputEnded = false;        // becomes true when the input stream is closed

void cutEnd(string& s) {
    while (s.size() > 0 && (s[s.size() - 1] == ' ' || s[s.size() - 1] == '\t'))
        s.erase(s.size() - 1, 1);
}

string trimText(const string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    string r = s.substr(a);
    while (r.size() > 0 && (r[r.size() - 1] == ' ' || r[r.size() - 1] == '\t' || r[r.size() - 1] == '\r'))
        r.erase(r.size() - 1, 1);
    return r;
}

// Reads ONE line of a comma separated file. Returns number of fields, -1 at end of file.
int readRecord(ifstream& file, string fields[], int maxFields) {
    char ch;
    string word = "";
    int n = 0;
    bool readSomething = false;
    while (file.get(ch)) {
        readSomething = true;
        if (ch == '\r') continue;
        if (ch == '\n') break;
        if (ch == ',') {
            cutEnd(word);
            if (n < maxFields) fields[n++] = word;
            word = "";
        }
        else if ((ch == ' ' || ch == '\t') && word == "") { }
        else word += ch;
    }
    if (!readSomething) return -1;
    if (word != "" || n > 0) {
        cutEnd(word);
        if (n < maxFields) fields[n++] = word;
    }
    return n;
}

// Prefix + digits only (P101, RK05, RB12, C3, L01, O101, CU12)
bool checkId(const string& id, const string& prefix) {
    if (id.size() <= prefix.size()) return false;
    if (id.substr(0, prefix.size()) != prefix) return false;
    for (size_t i = prefix.size(); i < id.size(); i++)
        if (id[i] < '0' || id[i] > '9') return false;
    return true;
}

// Reads one line from the keyboard. Never crashes on bad input.
string readLine() {
    string s;
    if (!getline(cin, s)) {
        inputEnded = true;
        cin.clear();
        return "";
    }
    return trimText(s);
}

string ask(const string& prompt) {
    cout << prompt;
    return readLine();
}

bool parseInt(const string& s, int& v) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') i = 1;
    if (i >= s.size() || s.size() - i > 9) return false;
    for (size_t j = i; j < s.size(); j++)
        if (s[j] < '0' || s[j] > '9') return false;
    v = atoi(s.c_str());
    return true;
}

bool parseDouble(const string& s, double& v) {
    if (s.empty()) return false;
    istringstream ss(s);
    char extra;
    if (!(ss >> v)) return false;
    if (ss >> extra) return false;
    return v == v;
}

bool askInt(const string& prompt, int& v) {
    string s = ask(prompt);
    if (!parseInt(s, v)) { if (!inputEnded) cout << "Invalid whole number.\n"; return false; }
    return true;
}

bool askDouble(const string& prompt, double& v) {
    string s = ask(prompt);
    if (!parseDouble(s, v)) { if (!inputEnded) cout << "Invalid number.\n"; return false; }
    return true;
}

// Menu choice. -1 = invalid text. 0 when the input stream has ended (leaves all menus).
int getChoice() {
    string s = readLine();
    if (inputEnded) return 0;
    int v;
    if (!parseInt(s, v)) return -1;
    return v;
}

// =====================================================================
//  ROUTE (list of locations + distance). Memory is owned by the Route.
// =====================================================================

struct Route {
    string* nodes;
    int len;
    int dist;
    Route() { nodes = NULL; len = 0; dist = 0; }
    ~Route() { delete[] nodes; }
    void clear() { delete[] nodes; nodes = NULL; len = 0; dist = 0; }
private:
    Route(const Route&);                // copying is not allowed
    Route& operator=(const Route&);
};

void printRoute(const Route& r) {
    for (int i = 0; i < r.len; i++)
        cout << r.nodes[i] << (i < r.len - 1 ? " -> " : "");
}

// =====================================================================
//  MODULE 1: WAREHOUSE GRAPH (adjacency list, BFS, Dijkstra)
//  ONE Graph object is shared by Modules 1, 5, 6 and 7.
// =====================================================================

struct Location;

struct Edge {
    Location* to;
    int dist;
    bool open;
    Edge* next;
    Edge(Location* t, int d, bool o) { to = t; dist = d; open = o; next = NULL; }
};

struct Location {
    string id, type, name;
    Edge* edges;
    Location* next;
    int index;          // temporary number used by BFS / Dijkstra
    Location(const string& i, const string& t, const string& n) {
        id = i; type = t; name = n; edges = NULL; next = NULL; index = 0;
    }
};

struct BFSNode {                // manual FIFO queue node for BFS
    Location* loc;
    BFSNode* next;
    BFSNode(Location* l) { loc = l; next = NULL; }
};

class Graph {
    Location* head;
    Location* tail;
    int count;

    int numberLocations() {             // gives every location an index 0..count-1
        int i = 0;
        for (Location* p = head; p != NULL; p = p->next) p->index = i++;
        return i;
    }

    // Dijkstra. Equal distance -> fewer locations -> smaller ID of previous location.
    // Blocked pathways are ignored. Fills 'out' when it is not NULL.
    bool dijkstra(const string& from, const string& to, int& result, Route* out) {
        Location* s = findLocation(from);
        Location* t = findLocation(to);
        if (s == NULL || t == NULL) return false;
        int n = numberLocations();
        Location** arr = new Location*[n];
        int* dist = new int[n];
        int* hops = new int[n];
        int* prev = new int[n];
        bool* done = new bool[n];
        for (Location* p = head; p != NULL; p = p->next) arr[p->index] = p;
        for (int i = 0; i < n; i++) { dist[i] = INF; hops[i] = INF; prev[i] = -1; done[i] = false; }
        dist[s->index] = 0;
        hops[s->index] = 1;

        for (int step = 0; step < n; step++) {
            int u = -1;
            for (int i = 0; i < n; i++) {
                if (done[i] || dist[i] == INF) continue;
                if (u == -1 || dist[i] < dist[u] ||
                    (dist[i] == dist[u] && hops[i] < hops[u]) ||
                    (dist[i] == dist[u] && hops[i] == hops[u] && arr[i]->id < arr[u]->id))
                    u = i;
            }
            if (u == -1) break;
            done[u] = true;
            if (u == t->index) break;
            for (Edge* e = arr[u]->edges; e != NULL; e = e->next) {
                if (!e->open) continue;
                int v = e->to->index;
                if (done[v]) continue;
                int nd = dist[u] + e->dist;
                int nh = hops[u] + 1;
                bool better = false;
                if (nd < dist[v]) better = true;
                else if (nd == dist[v] && nh < hops[v]) better = true;
                else if (nd == dist[v] && nh == hops[v] && prev[v] != -1 && arr[u]->id < arr[prev[v]]->id)
                    better = true;
                if (better) { dist[v] = nd; hops[v] = nh; prev[v] = u; }
            }
        }

        bool found = (dist[t->index] != INF);
        if (found) {
            result = dist[t->index];
            if (out != NULL) {
                out->clear();
                out->dist = result;
                out->len = hops[t->index];
                out->nodes = new string[out->len];
                int cur = t->index;
                for (int i = out->len - 1; i >= 0 && cur != -1; i--) {
                    out->nodes[i] = arr[cur]->id;
                    cur = prev[cur];
                }
            }
        }
        delete[] arr; delete[] dist; delete[] hops; delete[] prev; delete[] done;
        return found;
    }

public:
    Graph() { head = NULL; tail = NULL; count = 0; }

    ~Graph() {
        while (head != NULL) {
            Location* l = head;
            head = head->next;
            Edge* e = l->edges;
            while (e != NULL) { Edge* q = e->next; delete e; e = q; }
            delete l;
        }
    }

    int getCount() const { return count; }

    Location* findLocation(const string& id) const {
        for (Location* p = head; p != NULL; p = p->next)
            if (p->id == id) return p;
        return NULL;
    }
    bool hasLocation(const string& id) const { return findLocation(id) != NULL; }

    string typeOf(const string& id) const {
        Location* l = findLocation(id);
        return l == NULL ? "" : l->type;
    }
    string getIdAt(int i) const {
        Location* p = head;
        while (p != NULL && i > 0) { p = p->next; i--; }
        return p == NULL ? "" : p->id;
    }
    string getTypeAt(int i) const {
        Location* p = head;
        while (p != NULL && i > 0) { p = p->next; i--; }
        return p == NULL ? "" : p->type;
    }

    static bool validType(const string& t) { return t == "RACK" || t == "PACKING" || t == "CHARGING"; }

    bool addLocation(const string& id, const string& type, const string& name) {
        if (!checkId(id, "L") || !validType(type) || name == "" || findLocation(id) != NULL) return false;
        Location* l = new Location(id, type, name);
        if (tail == NULL) head = tail = l;
        else { tail->next = l; tail = l; }
        count++;
        return true;
    }

    Edge* findEdge(Location* from, const string& toId) const {
        if (from == NULL) return NULL;
        for (Edge* e = from->edges; e != NULL; e = e->next)
            if (e->to->id == toId) return e;
        return NULL;
    }

    // -1 = no pathway, 0 = BLOCKED, 1 = OPEN
    int pathStatus(const string& a, const string& b) const {
        Edge* e = findEdge(findLocation(a), b);
        if (e == NULL) return -1;
        return e->open ? 1 : 0;
    }
    bool edgeOpen(const string& a, const string& b) const { return pathStatus(a, b) == 1; }

    bool addPath(const string& a, const string& b, int d, bool open) {
        Location* x = findLocation(a);
        Location* y = findLocation(b);
        if (x == NULL || y == NULL || x == y || d <= 0) return false;
        if (findEdge(x, b) != NULL) return false;
        Edge* e1 = new Edge(y, d, open); e1->next = x->edges; x->edges = e1;
        Edge* e2 = new Edge(x, d, open); e2->next = y->edges; y->edges = e2;
        return true;
    }

    static void unlinkEdge(Location* from, const string& toId) {
        Edge* prev = NULL;
        Edge* cur = from->edges;
        while (cur != NULL && cur->to->id != toId) { prev = cur; cur = cur->next; }
        if (cur == NULL) return;
        if (prev != NULL) prev->next = cur->next;
        else from->edges = cur->next;
        delete cur;
    }

    bool removePath(const string& a, const string& b) {
        Location* x = findLocation(a);
        Location* y = findLocation(b);
        if (x == NULL || y == NULL || findEdge(x, b) == NULL) return false;
        unlinkEdge(x, b);
        unlinkEdge(y, a);
        return true;
    }

    // Sets OPEN / BLOCKED on both directions
    bool setOpen(const string& a, const string& b, bool open) {
        Edge* e1 = findEdge(findLocation(a), b);
        Edge* e2 = findEdge(findLocation(b), a);
        if (e1 == NULL || e2 == NULL) return false;
        e1->open = open;
        e2->open = open;
        return true;
    }

    // BFS reachability (blocked pathways ignored)
    bool connectedBFS(const string& a, const string& b) {
        Location* s = findLocation(a);
        Location* t = findLocation(b);
        if (s == NULL || t == NULL) return false;
        if (s == t) return true;
        int n = numberLocations();
        bool* seen = new bool[n];
        for (int i = 0; i < n; i++) seen[i] = false;
        BFSNode* front = new BFSNode(s);
        BFSNode* rear = front;
        seen[s->index] = true;
        bool found = false;
        while (front != NULL && !found) {
            BFSNode* cur = front;
            front = front->next;
            if (front == NULL) rear = NULL;
            for (Edge* e = cur->loc->edges; e != NULL; e = e->next) {
                if (!e->open || seen[e->to->index]) continue;
                seen[e->to->index] = true;
                if (e->to == t) { found = true; break; }
                BFSNode* nb = new BFSNode(e->to);
                if (rear == NULL) front = rear = nb;
                else { rear->next = nb; rear = nb; }
            }
            delete cur;
        }
        while (front != NULL) { BFSNode* q = front->next; delete front; front = q; }
        delete[] seen;
        return found;
    }

    bool shortestDistance(const string& from, const string& to, int& result) {
        return dijkstra(from, to, result, NULL);
    }
    bool shortestPath(const string& from, const string& to, Route& out) {
        int d;
        return dijkstra(from, to, d, &out);
    }

    bool loadLocations(const char* fileName) {
        ifstream in(fileName);
        if (!in) return false;
        string f[3];
        int n, loaded = 0;
        while ((n = readRecord(in, f, 3)) != -1) {
            if (n < 3 || f[0] == "LocationID") continue;
            if (addLocation(f[0], f[1], f[2])) loaded++;
            else cout << "  locations.txt: rejected record " << f[0] << "\n";
        }
        cout << "  " << loaded << " locations loaded.\n";
        return true;
    }

    bool loadPaths(const char* fileName) {
        ifstream in(fileName);
        if (!in) return false;
        string f[4];
        int n, loaded = 0;
        while ((n = readRecord(in, f, 4)) != -1) {
            if (n < 4 || f[0] == "LocationID1") continue;
            int d;
            if (parseInt(f[2], d) && (f[3] == "OPEN" || f[3] == "BLOCKED") &&
                addPath(f[0], f[1], d, f[3] == "OPEN")) loaded++;
            else cout << "  pathways.txt: rejected record " << f[0] << "," << f[1] << "\n";
        }
        cout << "  " << loaded << " pathways loaded.\n";
        return true;
    }

    void displayLocations() const {
        cout << "\n--- Warehouse locations (" << count << ") ---\n";
        for (Location* p = head; p != NULL; p = p->next)
            cout << left << setw(6) << p->id << setw(10) << p->type << p->name << "\n";
    }

    void displayConnections() const {
        cout << "\n--- Locations and connections ---\n";
        for (Location* p = head; p != NULL; p = p->next) {
            cout << p->id << " (" << p->type << "): ";
            if (p->edges == NULL) cout << "(no pathways)";
            for (Edge* e = p->edges; e != NULL; e = e->next)
                cout << e->to->id << "[" << e->dist << (e->open ? "" : ",*BLOCKED*") << "] ";
            cout << "\n";
        }
    }

    void displayLocation(const string& id) const {
        Location* l = findLocation(id);
        if (l == NULL) { cout << "Location not found.\n"; return; }
        cout << l->id << " | " << l->type << " | " << l->name << "\n  Connections: ";
        if (l->edges == NULL) cout << "(none)";
        for (Edge* e = l->edges; e != NULL; e = e->next)
            cout << e->to->id << "[" << e->dist << (e->open ? "" : ",BLOCKED") << "] ";
        cout << "\n";
    }
};
// =====================================================================
//  MODULE 2: PRODUCT INVENTORY  (AVL Tree + Linked List of racks)
// =====================================================================

// Each reservation of a rack (linked list)
struct Reservation {
    string orderId;
    int qty;
    Reservation* next;
    Reservation(const string& o, int q) { orderId = o; qty = q; next = NULL; }
};

// Each rack that stores a product (linked list inside every product)
struct RackStock {
    string rackId;
    int total;
    int reserved;
    Reservation* reservations;
    RackStock* next;
    RackStock(const string& r, int q) {
        rackId = r; total = q; reserved = 0;
        reservations = NULL; next = NULL;
    }
};

// One node of the AVL tree = one product
struct Product {
    string id, name;
    double weight;
    int reorderLevel;
    int height;
    RackStock* racks;       // head of rack linked list
    Product* left;
    Product* right;
    Product(const string& i, const string& n, double w, int r) {
        id = i; name = n; weight = w; reorderLevel = r;
        height = 1; racks = NULL; left = NULL; right = NULL;
    }
};

class InventoryTree {
    Product* root;

    // ---------- AVL helper functions ----------
    int getHeight(Product* n) { return n ? n->height : 0; }

    int bigger(int a, int b) { return a > b ? a : b; }

    void updateHeight(Product* n) {
        n->height = 1 + bigger(getHeight(n->left), getHeight(n->right));
    }

    int getBalance(Product* n) {
        return n ? getHeight(n->left) - getHeight(n->right) : 0;
    }

    Product* rotateRight(Product* y) {
        Product* x = y->left;
        y->left = x->right;
        x->right = y;
        updateHeight(y);
        updateHeight(x);
        return x;
    }

    Product* rotateLeft(Product* x) {
        Product* y = x->right;
        x->right = y->left;
        y->left = x;
        updateHeight(x);
        updateHeight(y);
        return y;
    }

    // Fix the balance of node n (used after insert and delete)
    Product* rebalance(Product* n) {
        updateHeight(n);
        int b = getBalance(n);
        if (b > 1) {                                    // left heavy
            if (getBalance(n->left) < 0)                // left-right case
                n->left = rotateLeft(n->left);
            return rotateRight(n);
        }
        if (b < -1) {                                   // right heavy
            if (getBalance(n->right) > 0)               // right-left case
                n->right = rotateRight(n->right);
            return rotateLeft(n);
        }
        return n;
    }

    // ---------- memory cleaning ----------
    void freeRacks(RackStock* r) {
        while (r != NULL) {
            RackStock* nextRack = r->next;
            Reservation* p = r->reservations;
            while (p != NULL) {
                Reservation* q = p->next;
                delete p;
                p = q;
            }
            delete r;
            r = nextRack;
        }
    }

    void freeTree(Product* n) {
        if (n == NULL) return;
        freeTree(n->left);
        freeTree(n->right);
        freeRacks(n->racks);
        delete n;
    }

    // ---------- insert / delete ----------
    Product* insertNode(Product* n, Product* fresh) {
        if (n == NULL) return fresh;
        if (fresh->id < n->id) n->left = insertNode(n->left, fresh);
        else n->right = insertNode(n->right, fresh);
        return rebalance(n);
    }

    Product* minNode(Product* n) {
        while (n->left != NULL) n = n->left;
        return n;
    }

    bool hasReservation(Product* n) {
        // DS: a product cannot be deleted while any rack holds a reservation for it.
        for (RackStock* r = n->racks; r != NULL; r = r->next)
            if (r->reserved > 0) return true;
        return false;
    }

    Product* deleteNode(Product* n, string id, bool& deleted) {
        if (n == NULL) return NULL;

        if (id < n->id) n->left = deleteNode(n->left, id, deleted);
        else if (id > n->id) n->right = deleteNode(n->right, id, deleted);
        else {
            // product found
            if (hasReservation(n)) return n;        // cannot delete
            deleted = true;

            if (n->left == NULL || n->right == NULL) {      // 0 or 1 child
                Product* child = n->left ? n->left : n->right;
                freeRacks(n->racks);
                delete n;
                return child;
            }
            // 2 children: copy the smallest node of right side here
            Product* s = minNode(n->right);
            freeRacks(n->racks);
            n->id = s->id;
            n->name = s->name;
            n->weight = s->weight;
            n->reorderLevel = s->reorderLevel;
            n->racks = s->racks;
            s->racks = NULL;
            bool temp = false;
            n->right = deleteNode(n->right, s->id, temp);
        }
        return rebalance(n);
    }

    // ---------- display ----------
    void showInOrder(Product* n) {
        if (n == NULL) return;
        showInOrder(n->left);

        displayProduct(n);

        showInOrder(n->right);
    }

    void showLow(Product* n) {
        if (n == NULL) return;
        showLow(n->left);
        int available = 0;
        for (RackStock* r = n->racks; r != NULL; r = r->next)
            available += r->total - r->reserved;
        if (available < n->reorderLevel)
            cout << n->id << " - " << n->name << " (available " << available
            << ", reorder level " << n->reorderLevel << ")\n";
        showLow(n->right);
    }

    RackStock* findRack(Product* p, const string& rackId) {
        for (RackStock* r = p->racks; r != NULL; r = r->next)
            if (r->rackId == rackId) return r;
        return NULL;
    }

    void releaseInTree(Product* n, const string& orderId);

public:
    InventoryTree() { root = NULL; }
    ~InventoryTree() { freeTree(root); }

    Product* findProduct(const string& id) {
        Product* p = root;
        while (p != NULL) {
            if (id == p->id) return p;
            if (id < p->id) p = p->left;
            else p = p->right;
        }
        return NULL;
    }

    bool addProduct(const string& id, const string& name, double weight, int reorder) {
        if (!checkId(id, "P") || weight <= 0 || reorder < 0) return false;
        if (findProduct(id) != NULL) return false;
        root = insertNode(root, new Product(id, name, weight, reorder));
        return true;
    }

    bool deleteProduct(const string& id) {
        bool deleted = false;
        root = deleteNode(root, id, deleted);
        return deleted;
    }

    bool addRack(const string& productId, const string& rackId, int qty) {
        Product* p = findProduct(productId);
        if (p == NULL || !checkId(rackId, "RK") || qty < 0) return false;
        if (findRack(p, rackId) != NULL) return false;      // already added
        RackStock* r = new RackStock(rackId, qty);
        r->next = p->racks;                                 // add at front
        p->racks = r;
        return true;
    }

    bool updateQty(const string& productId, const string& rackId, int newTotal) {
        Product* p = findProduct(productId);
        if (p == NULL || newTotal < 0) return false;
        RackStock* r = findRack(p, rackId);
        if (r == NULL || newTotal < r->reserved) return false;
        r->total = newTotal;
        return true;
    }

    bool removeRack(const string& productId, const string& rackId) {
        Product* p = findProduct(productId);
        if (p == NULL) return false;
        RackStock* prev = NULL;
        RackStock* cur = p->racks;
        while (cur != NULL && cur->rackId != rackId) {
            prev = cur;
            cur = cur->next;
        }
        if (cur == NULL || cur->total != 0 || cur->reserved != 0) return false;
        if (prev != NULL) prev->next = cur->next;
        else p->racks = cur->next;
        delete cur;
        return true;
    }

    // Reserve qty of a product on a rack for an order
    bool reserve(const string& productId, const string& rackId, const string& orderId, int qty) {
        Product* p = findProduct(productId);
        if (p == NULL || qty <= 0) return false;
        RackStock* r = findRack(p, rackId);
        if (r == NULL || r->total - r->reserved < qty) return false;
        Reservation* x = new Reservation(orderId, qty);
        x->next = r->reservations;
        r->reservations = x;
        r->reserved += qty;
        return true;
    }

    // Cancel a reservation (stock stays in the rack)
    bool release(const string& productId, const string& rackId, const string& orderId, int qty) {
        Product* p = findProduct(productId);
        if (p == NULL || qty <= 0 || orderId == "") return false;
        RackStock* r = findRack(p, rackId);
        if (r == NULL) return false;

        // First confirm that this order has enough reserved quantity.
        int orderTotal = 0;
        for (Reservation* x = r->reservations; x != NULL; x = x->next)
            if (x->orderId == orderId) orderTotal += x->qty;
        if (orderTotal < qty) return false;

        // Release across one or more reservation nodes for the same order.
        Reservation* prev = NULL;
        Reservation* cur = r->reservations;
        int remaining = qty;
        while (cur != NULL && remaining > 0) {
            if (cur->orderId == orderId) {
                int take = (cur->qty < remaining) ? cur->qty : remaining;
                cur->qty -= take;
                remaining -= take;
                r->reserved -= take;
                if (cur->qty == 0) {
                    Reservation* old = cur;
                    cur = cur->next;
                    if (prev != NULL) prev->next = cur;
                    else r->reservations = cur;
                    delete old;
                    continue;
                }
            }
            prev = cur;
            cur = cur->next;
        }
        return true;
    }

    // Robot picked the items: remove reservation AND reduce the stock
    bool pickReserved(const string& productId, const string& rackId, const string& orderId, int qty) {
        Product* p = findProduct(productId);
        if (p == NULL || qty <= 0) return false;
        RackStock* r = findRack(p, rackId);
        if (r == NULL || r->total < qty) return false;
        if (!release(productId, rackId, orderId, qty)) return false;
        r->total -= qty;
        return true;
    }

    // Release every reservation of one order (used when an order is cancelled)
    void releaseAllForOrder(const string& orderId) { releaseInTree(root, orderId); }

    void displayProduct(Product* n) {
        cout << "\n" << n->id << " | " << n->name << " | Weight: " << n->weight
             << " kg | Reorder level: " << n->reorderLevel << "\n";
        int total = 0, reserved = 0;
        if (n->racks == NULL) cout << "   (no racks)\n";
        for (RackStock* r = n->racks; r != NULL; r = r->next) {
            cout << "   " << r->rackId << "  Total=" << r->total << "  Reserved=" << r->reserved
                 << "  Available=" << r->total - r->reserved;
            if (r->reservations != NULL) {
                cout << "  [";
                for (Reservation* x = r->reservations; x != NULL; x = x->next)
                    cout << x->orderId << ":" << x->qty << (x->next ? " " : "");
                cout << "]";
            }
            cout << "\n";
            total += r->total;
            reserved += r->reserved;
        }
        cout << "   TOTAL STOCK=" << total << "  AVAILABLE STOCK=" << total - reserved << "\n";
    }

    void displayAll() {
        if (root == NULL) { cout << "No products loaded.\n"; return; }
        showInOrder(root);
    }

    void displayLowStock() {
        cout << "\n--- Products below reorder level ---\n";
        if (root == NULL) cout << "No products loaded.\n";
        else showLow(root);
    }
};

// ---------- Rack directory (RackID -> LocationID), simple linked list ----------

struct RackLocation {
    string rackId, locationId;
    RackLocation* next;
    RackLocation(const string& r, const string& l) { rackId = r; locationId = l; next = NULL; }
};

class RackDirectory {
    RackLocation* head;
public:
    RackDirectory() { head = NULL; }
    ~RackDirectory() {
        while (head != NULL) {
            RackLocation* p = head;
            head = head->next;
            delete p;
        }
    }
    bool exists(const string& rackId) const {
        for (RackLocation* p = head; p != NULL; p = p->next)
            if (p->rackId == rackId) return true;
        return false;
    }
    string getLocation(const string& rackId) const {
        for (RackLocation* p = head; p != NULL; p = p->next)
            if (p->rackId == rackId) return p->locationId;
        return "";
    }
    bool add(const string& rackId, const string& locationId) {
        if (!checkId(rackId, "RK") || locationId == "" || exists(rackId)) return false;
        RackLocation* p = new RackLocation(rackId, locationId);
        p->next = head;
        head = p;
        return true;
    }
    void display() const {
        cout << "\n--- Rack locations ---\n";
        if (head == NULL) cout << "No racks loaded.\n";
        for (RackLocation* p = head; p != NULL; p = p->next)
            cout << p->rackId << " -> " << p->locationId << "\n";
    }
};

// Loads products.txt, racks.txt and inventory.txt
bool loadInventoryFiles(InventoryTree& tree, RackDirectory& racks, Graph& graph) {
    bool loadedProduct = false;
    int nProducts = 0, nRacks = 0, nStock = 0;
    string f[5];
    int n;

    ifstream f1("products.txt");
    if (f1) {
        while ((n = readRecord(f1, f, 5)) != -1) {
            if (n < 4 || f[0] == "ProductID") continue;
            double w; int lv;
            if (parseDouble(f[2], w) && parseInt(f[3], lv) && tree.addProduct(f[0], f[1], w, lv)) {
                loadedProduct = true; nProducts++;
            }
            else cout << "  products.txt: rejected record " << f[0] << "\n";
        }
    }
    else cout << "  products.txt not found.\n";

    ifstream f2("racks.txt");
    if (f2) {
        while ((n = readRecord(f2, f, 5)) != -1) {
            if (n < 2 || f[0] == "RackID") continue;
            if (graph.typeOf(f[1]) == "RACK" && racks.add(f[0], f[1])) nRacks++;
            else cout << "  racks.txt: rejected record " << f[0] << " (needs a RACK location)\n";
        }
    }
    else cout << "  racks.txt not found.\n";

    ifstream f3("inventory.txt");
    if (f3) {
        while ((n = readRecord(f3, f, 5)) != -1) {
            if (n < 3 || f[0] == "ProductID") continue;
            int q;
            if (racks.exists(f[1]) && parseInt(f[2], q) && tree.addRack(f[0], f[1], q)) nStock++;
            else cout << "  inventory.txt: rejected record " << f[0] << "," << f[1] << "\n";
        }
    }
    else cout << "  inventory.txt not found.\n";
    cout << "  " << nProducts << " products, " << nRacks << " racks, " << nStock << " stock records loaded.\n";
    return loadedProduct;
}

// =====================================================================
//  MODULE 4: ROBOT FLEET  (Inheritance + Linked List)
// =====================================================================

enum Status { AVAILABLE, ASSIGNED, WAITING_CHARGING, CHARGING, UNAVAILABLE };

string statusName(Status s) {
    if (s == AVAILABLE) return "Available";
    if (s == ASSIGNED) return "Assigned";
    if (s == WAITING_CHARGING) return "Waiting for Charging";
    if (s == CHARGING) return "Charging";
    return "Unavailable";
}

// Parent class
class Robot {
protected:
    string id, location, task;
    double battery, capacity;
    Status status;
public:
    Robot(const string& i, const string& l, double b, double c) {
        id = i; location = l; battery = b; capacity = c;
        task = ""; status = AVAILABLE;
    }
    virtual ~Robot() {}

    // Every child class must give its own version of these 4 functions
    virtual string type() const = 0;
    virtual bool capacityValid() const = 0;
    virtual double batteryRate() const = 0;     // battery used per distance unit
    virtual bool canCarry(double totalWeight, double heaviestItem) const = 0;

    string getId() const { return id; }
    string getTask() const { return task; }
    string getLocation() const { return location; }
    double getBattery() const { return battery; }
    double getCapacity() const { return capacity; }
    Status getStatus() const { return status; }
    void setLocation(const string& l) { location = l; }
    void setBattery(double b) { battery = b; }
    void setStatus(Status s) { status = s; }

    bool assignTask(const string& t) {
        if (status != AVAILABLE || t == "") return false;
        task = t;
        status = ASSIGNED;
        return true;
    }

    bool releaseTask() {
        if (status != ASSIGNED) return false;
        task = "";
        status = AVAILABLE;             // DS: back to Available (battery < 20 is listed as needing charging)
        return true;
    }

    bool setMaintenance(bool goToMaintenance) {
        if (status == ASSIGNED || status == CHARGING || status == WAITING_CHARGING)
            return false;
        status = goToMaintenance ? UNAVAILABLE : AVAILABLE;
        return true;
    }

    void display() const {
        cout << left << setw(8) << id << setw(12) << type() << setw(12) << location
            << setw(9) << fixed << setprecision(1) << battery
            << setw(10) << capacity << setw(23) << statusName(status)
            << (task == "" ? "-" : task) << "\n";
    }
};

// Child classes
class Picker : public Robot {
public:
    Picker(const string& i, const string& l, double b, double c) : Robot(i, l, b, c) {}
    string type() const { return "Picker"; }
    bool capacityValid() const { return capacity > 0 && capacity <= 15; }
    double batteryRate() const { return 0.20; }
    bool canCarry(double, double heaviest) const { return heaviest <= 5.0; }
};

class Carrier : public Robot {
public:
    Carrier(const string& i, const string& l, double b, double c) : Robot(i, l, b, c) {}
    string type() const { return "Carrier"; }
    bool capacityValid() const { return capacity >= 15 && capacity <= 30; }
    double batteryRate() const { return 0.25; }
    bool canCarry(double, double heaviest) const { return heaviest <= capacity; }
};

class HeavyDuty : public Robot {
public:
    HeavyDuty(const string& i, const string& l, double b, double c) : Robot(i, l, b, c) {}
    string type() const { return "Heavy-duty"; }
    bool capacityValid() const { return capacity > 0 && capacity <= 60; }
    double batteryRate() const { return 0.35; }
    // DS: only for orders with total weight above 15 kg or a product heavier than 10 kg
    bool canCarry(double total, double heaviest) const {
        return (total > 15 || heaviest > 10) && heaviest <= capacity;
    }
};

// Linked list of robots
class RobotFleet {
    struct Node {
        Robot* robot;
        Node* next;
        Node(Robot* r) { robot = r; next = NULL; }
    };
    Node* head;

public:
    RobotFleet() { head = NULL; }
    ~RobotFleet() {
        while (head != NULL) {
            Node* p = head;
            head = head->next;
            delete p->robot;
            delete p;
        }
    }

    Robot* findRobot(const string& id) const {
        for (Node* p = head; p != NULL; p = p->next)
            if (p->robot->getId() == id) return p->robot;
        return NULL;
    }

    int getCount() const {
        int c = 0;
        for (Node* p = head; p != NULL; p = p->next) c++;
        return c;
    }
    Robot* getAt(int i) const {
        Node* p = head;
        while (p != NULL && i > 0) { p = p->next; i--; }
        return p == NULL ? NULL : p->robot;
    }

    bool addRobot(Robot* r) {
        if (r == NULL) return false;
        if (!checkId(r->getId(), "RB") || findRobot(r->getId()) != NULL ||
            !r->capacityValid() || r->getBattery() < 0 || r->getBattery() > 100) {
            delete r;
            return false;
        }
        Node* p = new Node(r);
        p->next = head;
        head = p;
        return true;
    }

    void printHeading() const {
        cout << left << setw(8) << "ID" << setw(12) << "Type" << setw(12) << "Location"
            << setw(9) << "Battery" << setw(10) << "Capacity" << setw(23) << "Status"
            << "Task\n";
    }

    void showAll() const {
        printHeading();
        if (head == NULL) cout << "No robots.\n";
        for (Node* p = head; p != NULL; p = p->next) p->robot->display();
    }

    void showAvailable() const {
        printHeading();
        bool found = false;
        for (Node* p = head; p != NULL; p = p->next)
            if (p->robot->getStatus() == AVAILABLE) {
                p->robot->display();
                found = true;
            }
        if (!found) cout << "No available robots.\n";
    }

    // Module 7: robots with battery below 20%
    void showLowBattery() const {
        printHeading();
        bool found = false;
        for (Node* p = head; p != NULL; p = p->next)
            if (p->robot->getBattery() < 20) {
                p->robot->display();
                found = true;
            }
        if (!found) cout << "No robot has battery below 20%.\n";
    }

    bool updateBattery(const string& id, double b) {
        Robot* r = findRobot(id);
        if (r == NULL || b < 0 || b > 100) return false;
        if (r->getStatus() == CHARGING) return false;
        r->setBattery(b);
        return true;
    }

    bool load(const char* fileName, Graph& graph) {
        ifstream in(fileName);
        if (!in) return false;
        string f[5];
        int n, loaded = 0;
        while ((n = readRecord(in, f, 5)) != -1) {
            if (n < 5 || f[0] == "RobotID") continue;
            double battery, capacity;
            if (!parseDouble(f[3], battery) || !parseDouble(f[4], capacity)) {
                cout << "  robots.txt: rejected record " << f[0] << "\n"; continue;
            }
            Robot* r = NULL;
            if (f[1] == "PICKER") r = new Picker(f[0], f[2], battery, capacity);
            else if (f[1] == "CARRIER") r = new Carrier(f[0], f[2], battery, capacity);
            else if (f[1] == "HEAVYDUTY") r = new HeavyDuty(f[0], f[2], battery, capacity);
            if (r == NULL || !graph.hasLocation(f[2]) || !addRobot(r)) {
                if (r != NULL && !graph.hasLocation(f[2])) delete r;
                cout << "  robots.txt: rejected record " << f[0] << "\n";
            }
            else loaded++;
        }
        cout << "  " << loaded << " robots loaded.\n";
        return true;
    }
};


// (declared inside InventoryTree above)
void InventoryTree::releaseInTree(Product* n, const string& orderId) {
    if (n == NULL) return;
    releaseInTree(n->left, orderId);
    releaseInTree(n->right, orderId);
    for (RackStock* r = n->racks; r != NULL; r = r->next) {
        int sum = 0;
        for (Reservation* x = r->reservations; x != NULL; x = x->next)
            if (x->orderId == orderId) sum += x->qty;
        if (sum > 0) release(n->id, r->rackId, orderId, sum);
    }
}

// =====================================================================
//  MODULE 7: BATTERY AND CHARGING (FIFO queue per station + Dijkstra)
// =====================================================================

struct QueueNode {
    string robotId;
    QueueNode* next;
    QueueNode(const string& id) { robotId = id; next = NULL; }
};

// FIFO queue (linked list with front and rear pointers)
class RobotQueue {
    QueueNode* front;
    QueueNode* rear;
public:
    RobotQueue() { front = NULL; rear = NULL; }
    ~RobotQueue() {
        while (front != NULL) { QueueNode* p = front; front = front->next; delete p; }
    }
    bool contains(const string& id) const {
        for (QueueNode* p = front; p != NULL; p = p->next)
            if (p->robotId == id) return true;
        return false;
    }
    void enqueue(const string& id) {
        if (contains(id)) return;
        QueueNode* p = new QueueNode(id);
        if (rear == NULL) { front = p; rear = p; }
        else { rear->next = p; rear = p; }
    }
    bool dequeue(string& id) {
        if (front == NULL) return false;
        QueueNode* p = front;
        id = p->robotId;
        front = front->next;
        if (front == NULL) rear = NULL;
        delete p;
        return true;
    }
    bool removeRobot(const string& id) {
        QueueNode* prev = NULL;
        QueueNode* cur = front;
        while (cur != NULL && cur->robotId != id) { prev = cur; cur = cur->next; }
        if (cur == NULL) return false;
        if (prev != NULL) prev->next = cur->next;
        else front = cur->next;
        if (rear == cur) rear = prev;
        delete cur;
        return true;
    }
    void display() const {
        if (front == NULL) { cout << "(empty)"; return; }
        for (QueueNode* p = front; p != NULL; p = p->next)
            cout << p->robotId << (p->next ? " -> " : "");
    }
};

struct Station {
    string id, location;
    int slots;
    Robot* robots[MAX_SLOTS];       // robot in each slot (NULL = free); small bounded array
    RobotQueue waiting;             // each station has its own FIFO queue
    Station* next;
    Station() {
        slots = 0; next = NULL;
        for (int i = 0; i < MAX_SLOTS; i++) robots[i] = NULL;
    }
    int freeSlots() const {
        int f = 0;
        for (int i = 0; i < slots; i++) if (robots[i] == NULL) f++;
        return f;
    }
};

class ChargingManager {
    Station* head;
    RobotFleet& fleet;
    Graph& graph;

    Station* findStation(const string& id) {
        for (Station* s = head; s != NULL; s = s->next)
            if (s->id == id) return s;
        return NULL;
    }

    bool alreadyInSystem(const string& robotId) {
        for (Station* s = head; s != NULL; s = s->next) {
            for (int j = 0; j < s->slots; j++)
                if (s->robots[j] != NULL && s->robots[j]->getId() == robotId) return true;
            if (s->waiting.contains(robotId)) return true;
        }
        return false;
    }

    bool startCharging(Station& s, Robot* r) {
        for (int i = 0; i < s.slots; i++)
            if (s.robots[i] == NULL) {
                s.robots[i] = r;
                r->setStatus(CHARGING);
                r->setLocation(s.location);
                return true;
            }
        return false;
    }

    // Nearest reachable station the robot can travel to with its battery.
    // Prefers a free slot; otherwise nearest station overall. Ties -> smaller station ID.
    Station* chooseStation(Robot* r, bool& hasFreeSlot, int& dist) {
        Station* bestFree = NULL; int freeDist = INF;
        Station* bestFull = NULL; int fullDist = INF;
        for (Station* s = head; s != NULL; s = s->next) {
            int d;
            if (!graph.shortestDistance(r->getLocation(), s->location, d)) continue;
            if (r->getBattery() < d * r->batteryRate()) continue;     // cannot reach it
            if (s->freeSlots() > 0) {
                if (bestFree == NULL || d < freeDist || (d == freeDist && s->id < bestFree->id)) {
                    bestFree = s; freeDist = d;
                }
            }
            else if (bestFull == NULL || d < fullDist || (d == fullDist && s->id < bestFull->id)) {
                bestFull = s; fullDist = d;
            }
        }
        hasFreeSlot = (bestFree != NULL);
        dist = hasFreeSlot ? freeDist : fullDist;
        return hasFreeSlot ? bestFree : bestFull;
    }

public:
    ChargingManager(RobotFleet& f, Graph& g) : head(NULL), fleet(f), graph(g) {}
    ~ChargingManager() {
        while (head != NULL) { Station* s = head; head = head->next; delete s; }
    }

    bool load(const char* fileName) {
        ifstream in(fileName);
        if (!in) return false;
        string f[3];
        int n, loaded = 0;
        Station* tail = NULL;
        while ((n = readRecord(in, f, 3)) != -1) {
            if (n < 3 || f[0] == "ChargerID") continue;
            int slots;
            if (!checkId(f[0], "C") || !parseInt(f[2], slots) || slots <= 0 || slots > MAX_SLOTS ||
                graph.typeOf(f[1]) != "CHARGING" || findStation(f[0]) != NULL) {
                cout << "  chargers.txt: rejected record " << f[0] << "\n";
                continue;
            }
            Station* s = new Station();
            s->id = f[0]; s->location = f[1]; s->slots = slots;
            if (tail == NULL) head = tail = s;
            else { tail->next = s; tail = s; }
            loaded++;
        }
        cout << "  " << loaded << " charging stations loaded.\n";
        return true;
    }

    void showLowBattery() {
        cout << "\n--- Robots needing charging (battery below 20%) ---\n";
        fleet.showLowBattery();
    }

    void display() {
        cout << "\n--- Charging stations ---\n";
        if (head == NULL) { cout << "No charging stations loaded.\n"; return; }
        for (Station* s = head; s != NULL; s = s->next) {
            cout << s->id << " at " << s->location << " | Slots: " << s->slots
                 << " | Free: " << s->freeSlots() << "\n   Charging: ";
            bool any = false;
            for (int j = 0; j < s->slots; j++)
                if (s->robots[j] != NULL) { cout << s->robots[j]->getId() << " "; any = true; }
            if (!any) cout << "(none)";
            cout << "\n   Waiting (FIFO): ";
            s->waiting.display();
            cout << "\n";
        }
    }

    // Module 7 op 4: is a slot available?
    void checkSlot(const string& stationId) {
        Station* s = findStation(stationId);
        if (s == NULL) { cout << "Charging station not found.\n"; return; }
        cout << s->id << ": " << s->freeSlots() << " of " << s->slots << " slots free"
             << (s->freeSlots() > 0 ? " (slot AVAILABLE).\n" : " (NO free slot).\n");
    }

    // Module 7 op 3: only reports, does not move the robot
    void showNearestStation(const string& robotId) {
        Robot* r = fleet.findRobot(robotId);
        if (r == NULL) { cout << "Robot not found.\n"; return; }
        bool freeSlot; int d;
        Station* s = chooseStation(r, freeSlot, d);
        if (s == NULL) { cout << "No reachable charging station with enough battery.\n"; return; }
        cout << "Selected station: " << s->id << " at " << s->location << ", distance " << d
             << (freeSlot ? ", free slot available.\n" : ", all slots full (robot would join its queue).\n");
    }

    void requestCharging(const string& robotId) {
        Robot* r = fleet.findRobot(robotId);
        if (r == NULL) { cout << "Robot not found.\n"; return; }
        if (r->getStatus() != AVAILABLE && r->getStatus() != WAITING_CHARGING) {
            cout << "Only Available or Waiting-for-Charging robots can be charged "
                 << "(robots with a task cannot).\n";
            return;
        }
        if (r->getBattery() >= 20) { cout << "Robot battery is not below 20%.\n"; return; }
        if (alreadyInSystem(robotId)) { cout << "Robot is already charging or in a queue.\n"; return; }

        bool freeSlot; int dist;
        Station* s = chooseStation(r, freeSlot, dist);
        if (s == NULL) {
            cout << "Cannot reach any charging station with the current battery.\n"
                 << "The robot must be handled manually (Module 4 -> set Unavailable).\n";
            return;
        }
        double used = dist * r->batteryRate();
        r->setBattery(r->getBattery() - used);
        r->setLocation(s->location);
        if (freeSlot) {
            startCharging(*s, r);
            cout << "Robot " << robotId << " started charging at " << s->id << ". Distance " << dist
                 << ", battery used " << fixed << setprecision(1) << used << "%.\n";
        }
        else {
            s->waiting.enqueue(robotId);
            r->setStatus(WAITING_CHARGING);
            cout << "All reachable stations are full. Robot joined the FIFO queue of " << s->id
                 << ". Distance " << dist << ".\n";
        }
    }

    void completeCharging(const string& robotId) {
        for (Station* s = head; s != NULL; s = s->next) {
            for (int i = 0; i < s->slots; i++) {
                if (s->robots[i] != NULL && s->robots[i]->getId() == robotId) {
                    Robot* r = s->robots[i];
                    r->setBattery(100.0);
                    r->setStatus(AVAILABLE);
                    s->robots[i] = NULL;
                    cout << robotId << " is fully charged (100%) and Available at " << s->location << ".\n";
                    string nextId;
                    while (s->waiting.dequeue(nextId)) {
                        Robot* nx = fleet.findRobot(nextId);
                        if (nx != NULL && nx->getStatus() == WAITING_CHARGING) {
                            startCharging(*s, nx);
                            cout << nextId << " started charging automatically (FIFO).\n";
                            break;
                        }
                    }
                    return;
                }
            }
        }
        cout << "That robot is not charging at any station.\n";
    }

    void removeFromQueue(const string& robotId) {
        for (Station* s = head; s != NULL; s = s->next) {
            if (s->waiting.removeRobot(robotId)) {
                Robot* r = fleet.findRobot(robotId);
                if (r != NULL && r->getStatus() == WAITING_CHARGING) r->setStatus(AVAILABLE);
                cout << "Robot removed from the queue of " << s->id << " and set to Available.\n";
                return;
            }
        }
        cout << "Robot was not found in any queue.\n";
    }
};

// =====================================================================
//  MODULE 3: CUSTOMER ORDERS (linked lists + FIFO queue)
// =====================================================================

enum OrderStatus { ORDER_PENDING, ORDER_RESERVED, ORDER_ASSIGNED, ORDER_PARTIAL,
                   ORDER_COMPLETED, ORDER_CANCELLED };

string orderStatusName(OrderStatus s) {
    if (s == ORDER_PENDING) return "Pending";
    if (s == ORDER_RESERVED) return "Reserved";
    if (s == ORDER_ASSIGNED) return "Assigned";
    if (s == ORDER_PARTIAL) return "Partially Fulfilled";
    if (s == ORDER_COMPLETED) return "Completed";
    return "Cancelled";
}

struct OrderItem {
    string productId;
    int qty;
    int delivered;
    OrderItem* next;
    OrderItem(const string& p, int q) { productId = p; qty = q; delivered = 0; next = NULL; }
};

struct Order {
    string id, customerId;
    OrderStatus status;
    OrderItem* items;
    Order* next;
    Order(const string& i, const string& c) {
        id = i; customerId = c; status = ORDER_PENDING; items = NULL; next = NULL;
    }
};

struct OrderQueueNode {
    string orderId;
    OrderQueueNode* next;
    OrderQueueNode(const string& id) { orderId = id; next = NULL; }
};

class OrderManager {
    Order* head;
    Order* tail;
    OrderQueueNode* front;      // FIFO queue of Pending orders
    OrderQueueNode* rear;
    int queueSize;

    bool inQueue(const string& id) const {
        for (OrderQueueNode* q = front; q != NULL; q = q->next)
            if (q->orderId == id) return true;
        return false;
    }

public:
    OrderManager() { head = tail = NULL; front = rear = NULL; queueSize = 0; }
    ~OrderManager() {
        while (head != NULL) {
            Order* o = head;
            head = head->next;
            while (o->items != NULL) { OrderItem* i = o->items; o->items = i->next; delete i; }
            delete o;
        }
        while (front != NULL) { OrderQueueNode* q = front; front = front->next; delete q; }
    }

    Order* findOrder(const string& id) const {
        for (Order* o = head; o != NULL; o = o->next)
            if (o->id == id) return o;
        return NULL;
    }

    // ----- queue operations -----
    OrderQueueNode* getFront() const { return front; }
    int getQueueSize() const { return queueSize; }

    void enqueue(const string& id) {                    // new order joins at the rear
        if (inQueue(id)) return;
        OrderQueueNode* q = new OrderQueueNode(id);
        if (rear == NULL) front = rear = q;
        else { rear->next = q; rear = q; }
        queueSize++;
    }
    void enqueueFront(const string& id) {               // used by Cancel Assignment
        if (inQueue(id)) return;
        OrderQueueNode* q = new OrderQueueNode(id);
        q->next = front;
        front = q;
        if (rear == NULL) rear = q;
        queueSize++;
    }
    bool removeFromQueue(const string& id) {            // linear scan, O(n)
        OrderQueueNode* prev = NULL;
        OrderQueueNode* cur = front;
        while (cur != NULL && cur->orderId != id) { prev = cur; cur = cur->next; }
        if (cur == NULL) return false;
        if (prev != NULL) prev->next = cur->next;
        else front = cur->next;
        if (rear == cur) rear = prev;
        delete cur;
        queueSize--;
        return true;
    }

    // ----- order operations -----
    bool createOrder(const string& id, const string& customer, string& error) {
        if (!checkId(id, "O")) { error = "Order ID must look like O101."; return false; }
        if (!checkId(customer, "CU")) { error = "Customer ID must look like CU12."; return false; }
        if (findOrder(id) != NULL) { error = "Order ID already exists."; return false; }
        Order* o = new Order(id, customer);
        if (tail == NULL) head = tail = o;
        else { tail->next = o; tail = o; }
        enqueue(id);
        return true;
    }

    bool addItem(Order* o, const string& productId, int qty, InventoryTree& inv, string& error) {
        if (o->status != ORDER_PENDING) { error = "Items can only be added to a Pending order."; return false; }
        if (!checkId(productId, "P")) { error = "Product ID must look like P101."; return false; }
        if (qty <= 0) { error = "Quantity must be positive."; return false; }
        if (inv.findProduct(productId) == NULL) { error = "Product does not exist in the inventory."; return false; }
        for (OrderItem* i = o->items; i != NULL; i = i->next)
            if (i->productId == productId) { i->qty += qty; return true; }     // merge quantities
        OrderItem* n = new OrderItem(productId, qty);
        if (o->items == NULL) o->items = n;
        else { OrderItem* t = o->items; while (t->next != NULL) t = t->next; t->next = n; }
        return true;
    }

    void addDelivered(Order* o, const string& productId, int qty) {
        for (OrderItem* i = o->items; i != NULL; i = i->next)
            if (i->productId == productId) { i->delivered += qty; return; }
    }
    bool allDelivered(Order* o) const {
        if (o->items == NULL) return false;
        for (OrderItem* i = o->items; i != NULL; i = i->next)
            if (i->delivered < i->qty) return false;
        return true;
    }
    bool anyDelivered(Order* o) const {
        for (OrderItem* i = o->items; i != NULL; i = i->next)
            if (i->delivered > 0) return true;
        return false;
    }

    // Pending, Reserved and Assigned orders may be cancelled. Partial / Completed may not.
    bool canCancel(Order* o, string& reason) const {
        if (o->status == ORDER_PARTIAL) { reason = "A Partially Fulfilled order cannot be cancelled."; return false; }
        if (o->status == ORDER_COMPLETED) { reason = "A Completed order cannot be cancelled."; return false; }
        if (o->status == ORDER_CANCELLED) { reason = "The order is already cancelled."; return false; }
        return true;
    }

    void displayOne(Order* o) const {
        cout << "Order " << o->id << " | Customer " << o->customerId << " | Status: "
             << orderStatusName(o->status) << "\n";
        if (o->items == NULL) cout << "   (no items)\n";
        for (OrderItem* i = o->items; i != NULL; i = i->next)
            cout << "   " << i->productId << "  ordered " << i->qty << "  delivered " << i->delivered << "\n";
    }

    void displayAll() const {
        if (head == NULL) { cout << "No orders.\n"; return; }
        for (Order* o = head; o != NULL; o = o->next) displayOne(o);
    }

    void displayByStatus(OrderStatus st) const {
        bool found = false;
        cout << "\n--- " << orderStatusName(st) << " orders ---\n";
        for (Order* o = head; o != NULL; o = o->next)
            if (o->status == st) { displayOne(o); found = true; }
        if (!found) cout << "None.\n";
    }

    // front to rear, nothing is removed
    void displayQueue() const {
        if (front == NULL) { cout << "The pending queue is empty.\n"; return; }
        cout << "\n--- Pending queue (front to rear), size " << queueSize << " ---\n";
        int pos = 1;
        for (OrderQueueNode* q = front; q != NULL; q = q->next) {
            Order* o = findOrder(q->orderId);
            cout << pos++ << ". ";
            if (o != NULL) displayOne(o);
            else cout << q->orderId << "\n";
        }
    }

    void peek() const {
        if (front == NULL) { cout << "The pending queue is empty.\n"; return; }
        cout << "Front order (oldest pending), queue size " << queueSize << ":\n";
        Order* o = findOrder(front->orderId);
        if (o != NULL) displayOne(o);
    }

    // orders.txt : OrderID,CustomerID,ProductID,Qty,ProductID,Qty,...
    bool load(const char* fileName, InventoryTree& inv) {
        ifstream in(fileName);
        if (!in) return false;
        string f[40];
        int n, loaded = 0;
        while ((n = readRecord(in, f, 40)) != -1) {
            if (n < 4 || f[0] == "OrderID") continue;
            if (n % 2 != 0) { cout << "  orders.txt: rejected " << f[0] << " (item data incomplete)\n"; continue; }
            string err;
            // check every item first, so a bad record creates nothing
            bool ok = checkId(f[0], "O") && checkId(f[1], "CU") && findOrder(f[0]) == NULL;
            for (int i = 2; ok && i + 1 < n; i += 2) {
                int q;
                if (!checkId(f[i], "P") || !parseInt(f[i + 1], q) || q <= 0 || inv.findProduct(f[i]) == NULL)
                    ok = false;
            }
            if (!ok) { cout << "  orders.txt: rejected " << f[0] << "\n"; continue; }
            createOrder(f[0], f[1], err);
            Order* o = findOrder(f[0]);
            for (int i = 2; i + 1 < n; i += 2) {
                int q;
                parseInt(f[i + 1], q);
                addItem(o, f[i], q, inv, err);
            }
            loaded++;
        }
        cout << "  " << loaded << " orders loaded (queued in file order).\n";
        return true;
    }
};

// =====================================================================
//  MODULE 8: OPERATION HISTORY AND UNDO (manual stack)
// =====================================================================

enum OperationType { OP_BLOCK_PATH, OP_QUANTITY, OP_MAINTENANCE };

struct Operation {
    OperationType type;
    string id1, id2;            // pathway ends / product + rack / robot
    int oldQty, newQty;
    Status oldStatus;
    Operation* next;
    Operation(OperationType t) {
        type = t; oldQty = newQty = 0; oldStatus = AVAILABLE; next = NULL;
    }
};

class UndoStack {
    Operation* top;
    Graph& graph;
    InventoryTree& inventory;
    RobotFleet& fleet;

    void describe(Operation* o) const {
        if (o->type == OP_BLOCK_PATH)
            cout << "Block pathway " << o->id1 << " <-> " << o->id2 << " (old status OPEN)";
        else if (o->type == OP_QUANTITY)
            cout << "Quantity update " << o->id1 << " at " << o->id2 << ": old " << o->oldQty
                 << ", new " << o->newQty;
        else
            cout << "Robot maintenance change " << o->id1 << " (old status " << statusName(o->oldStatus) << ")";
    }

    void pop() {
        if (top == NULL) return;
        Operation* o = top;
        top = top->next;
        delete o;
    }

public:
    UndoStack(Graph& g, InventoryTree& i, RobotFleet& f) : top(NULL), graph(g), inventory(i), fleet(f) {}
    ~UndoStack() { while (top != NULL) pop(); }

    void push(Operation* o) { o->next = top; top = o; }

    void recordBlock(const string& a, const string& b) {
        Operation* o = new Operation(OP_BLOCK_PATH);
        o->id1 = a; o->id2 = b;
        push(o);
    }
    void recordQuantity(const string& productId, const string& rackId, int oldQ, int newQ) {
        Operation* o = new Operation(OP_QUANTITY);
        o->id1 = productId; o->id2 = rackId; o->oldQty = oldQ; o->newQty = newQ;
        push(o);
    }
    void recordMaintenance(const string& robotId, Status oldStatus) {
        Operation* o = new Operation(OP_MAINTENANCE);
        o->id1 = robotId; o->oldStatus = oldStatus;
        push(o);
    }

    void peek() const {
        if (top == NULL) { cout << "Operation history is empty.\n"; return; }
        cout << "Most recent operation: ";
        describe(top);
        cout << "\n";
    }

    void displayAll() const {
        if (top == NULL) { cout << "Operation history is empty.\n"; return; }
        cout << "\n--- Operation history (newest first) ---\n";
        int n = 1;
        for (Operation* o = top; o != NULL; o = o->next) { cout << n++ << ". "; describe(o); cout << "\n"; }
    }

    // Undo the latest operation. A rejected undo leaves everything unchanged.
    void undo() {
        if (top == NULL) { cout << "Nothing to undo. Operation history is empty.\n"; return; }
        if (top->type == OP_BLOCK_PATH) {
            if (!graph.setOpen(top->id1, top->id2, true)) {
                cout << "Undo rejected: the pathway no longer exists. State unchanged.\n";
                return;
            }
            cout << "Undo successful: pathway " << top->id1 << " <-> " << top->id2 << " is OPEN again.\n";
            pop();
        }
        else if (top->type == OP_QUANTITY) {
            Product* p = inventory.findProduct(top->id1);
            RackStock* rs = (p == NULL) ? NULL : getRackStockOf(p, top->id2);
            if (rs == NULL) {
                cout << "Undo rejected: the product or rack entry no longer exists. State unchanged.\n";
                return;
            }
            if (top->oldQty < rs->reserved) {
                cout << "Undo rejected: restored quantity " << top->oldQty << " would be lower than the reserved "
                     << "quantity " << rs->reserved << ". State unchanged.\n";
                return;
            }
            inventory.updateQty(top->id1, top->id2, top->oldQty);
            cout << "Undo successful: " << top->id1 << " at " << top->id2 << " restored to " << top->oldQty << ".\n";
            pop();
        }
        else {
            Robot* r = fleet.findRobot(top->id1);
            if (r == NULL) { cout << "Undo rejected: robot no longer exists. State unchanged.\n"; return; }
            if (r->getStatus() == ASSIGNED || r->getStatus() == CHARGING || r->getStatus() == WAITING_CHARGING) {
                cout << "Undo rejected: the robot now has a task or is charging/queued. State unchanged.\n";
                return;
            }
            r->setStatus(top->oldStatus);
            cout << "Undo successful: robot " << top->id1 << " status restored to " << statusName(top->oldStatus) << ".\n";
            pop();
        }
    }

    void discardTop() {
        if (top == NULL) { cout << "Operation history is empty.\n"; return; }
        pop();
        cout << "Top operation discarded (system state unchanged).\n";
    }

    // helper (the free function of Module 5/6 is defined later)
    static RackStock* getRackStockOf(Product* p, const string& rackId) {
        for (RackStock* r = p->racks; r != NULL; r = r->next)
            if (r->rackId == rackId) return r;
        return NULL;
    }
};

// =====================================================================
//  PICKING PLAN STRUCTURES (used by Module 5 and Module 6)
// =====================================================================

// One stop: take 'qty' units of a product from a rack
struct PlanStop {
    string productId, rackId, locationId;
    int qty;
    double unitWeight;
    double legBattery;      // battery used to reach this stop
    bool collected;         // becomes true after collection (no double deduction)
    Route route;            // route from the previous point to this rack
    PlanStop* next;
    PlanStop(const string& p, const string& r, const string& l, int q, double w) {
        productId = p; rackId = r; locationId = l; qty = q; unitWeight = w;
        legBattery = 0; collected = false; next = NULL;
    }
};

// One trip: visit some racks, then go to a packing station
struct Trip {
    string startLocation, packingId;
    PlanStop* stops;
    Route toPacking;
    double weight, battery;
    int distance;
    bool done;
    Trip* next;
    Trip(const string& start) {
        startLocation = start; packingId = ""; stops = NULL;
        weight = 0; battery = 0; distance = 0; done = false; next = NULL;
    }
};

// The complete picking plan of one order
struct Plan {
    string orderId, robotId;
    Trip* trips;
    int tripCount;
    int totalDistance;
    double totalBattery;
    Plan* next;
    Plan(const string& o, const string& r) {
        orderId = o; robotId = r; trips = NULL; tripCount = 0;
        totalDistance = 0; totalBattery = 0; next = NULL;
    }
};

void freeStopList(PlanStop* s) {
    while (s != NULL) {
        PlanStop* nextStop = s->next;
        delete s;
        s = nextStop;
    }
}

void freePlan(Plan* plan) {
    Trip* t = plan->trips;
    while (t != NULL) {
        Trip* nextTrip = t->next;
        freeStopList(t->stops);
        delete t;
        t = nextTrip;
    }
    delete plan;
}

// Battery used on one leg = distance * rate * (1 + 0.5 * carried / capacity)
double calcLegBattery(int dist, double rate, double carried, double capacity) {
    return dist * rate * (1 + 0.5 * carried / capacity);
}

// Nearest packing station from 'from' (distance tie -> smaller location ID)
bool addPackingRoute(Graph& graph, Trip* trip, const string& from, double rate, double capacity) {
    string bestId = "";
    int bestDist = INF;
    int n = graph.getCount();
    for (int i = 0; i < n; i++) {
        if (graph.getTypeAt(i) != "PACKING") continue;
        string id = graph.getIdAt(i);
        int d;
        if (!graph.shortestDistance(from, id, d)) continue;
        if (d < bestDist || (d == bestDist && id < bestId)) { bestDist = d; bestId = id; }
    }
    if (bestId == "") return false;
    if (!graph.shortestPath(from, bestId, trip->toPacking)) return false;
    trip->packingId = bestId;
    trip->distance += trip->toPacking.dist;
    trip->battery += calcLegBattery(trip->toPacking.dist, rate, trip->weight, capacity);
    return true;
}

RackStock* getRackStock(Product* p, const string& rackId) {
    for (RackStock* r = p->racks; r != NULL; r = r->next)
        if (r->rackId == rackId) return r;
    return NULL;
}

int availableOf(Product* p) {
    int a = 0;
    for (RackStock* r = p->racks; r != NULL; r = r->next) a += r->total - r->reserved;
    return a;
}

void displayPlan(Plan* plan) {
    cout << "\nOrder ID: " << plan->orderId << "\nAssigned Robot: " << plan->robotId << "\n";
    int number = 1;
    for (Trip* t = plan->trips; t != NULL; t = t->next) {
        cout << "\nTrip " << number++ << (t->done ? " [DONE]" : "") << ":\n";
        cout << "  Start: " << t->startLocation << "\n";
        for (PlanStop* s = t->stops; s != NULL; s = s->next) {
            cout << "  Visit Rack " << s->rackId << " (" << s->locationId << ")\n";
            cout << "      Route: "; printRoute(s->route);
            cout << "  [" << s->route.dist << " units]\n";
            cout << "      Collect " << s->productId << ": " << s->qty << " units"
                 << (s->collected ? " [collected]" : "") << "\n";
        }
        cout << "  Destination: Packing Station " << t->packingId << "\n";
        cout << "      Route: "; printRoute(t->toPacking);
        cout << "  [" << t->toPacking.dist << " units]\n";
        cout << "  Total Distance: " << t->distance << " units\n";
        cout << "  Total Weight: " << fixed << setprecision(1) << t->weight << " kg\n";
        cout << "  Estimated Battery Consumption: " << fixed << setprecision(1)
             << t->battery << "%\n";
    }
    cout << "\nPLAN TOTAL: " << plan->tripCount << " trip(s), distance "
         << plan->totalDistance << " units, battery " << fixed << setprecision(1)
         << plan->totalBattery << "%\n";
}

// Linked list of assigned plans (one plan per assigned order)
class PlanList {
    Plan* head;
public:
    PlanList() { head = NULL; }
    ~PlanList() {
        while (head != NULL) { Plan* p = head; head = head->next; freePlan(p); }
    }
    void add(Plan* p) { p->next = head; head = p; }
    Plan* find(const string& orderId) {
        for (Plan* p = head; p != NULL; p = p->next)
            if (p->orderId == orderId) return p;
        return NULL;
    }
    Plan* findByRobot(const string& robotId) {
        for (Plan* p = head; p != NULL; p = p->next)
            if (p->robotId == robotId) return p;
        return NULL;
    }
    bool remove(const string& orderId) {
        Plan* prev = NULL;
        Plan* cur = head;
        while (cur != NULL && cur->orderId != orderId) { prev = cur; cur = cur->next; }
        if (cur == NULL) return false;
        if (prev != NULL) prev->next = cur->next;
        else head = cur->next;
        freePlan(cur);
        return true;
    }
    void display() {
        if (head == NULL) { cout << "No assigned orders.\n"; return; }
        for (Plan* p = head; p != NULL; p = p->next) {
            int done = 0;
            for (Trip* t = p->trips; t != NULL; t = t->next) if (t->done) done++;
            cout << p->orderId << " -> robot " << p->robotId << " | trips done "
                 << done << "/" << p->tripCount << "\n";
        }
    }
};

// =====================================================================
//  MODULE 5: ROBOT ASSIGNMENT AND PICKING PLAN GENERATION
//  Heuristic: nearest-reachable-rack
//   - Rack allocation reference = robot's current location.
//   - Visit order = repeatedly the nearest rack (tie -> smaller RackID).
//   - Robot choice = fewest trips, then smallest distance, then smaller RobotID.
// =====================================================================

class PickingPlanner {
    InventoryTree& inventory;
    RackDirectory& racks;
    RobotFleet& fleet;
    Graph& graph;
    OrderManager& orders;
    PlanList& plans;

    bool alreadyPlanned(PlanStop* pool, const string& productId, const string& rackId) {
        for (PlanStop* s = pool; s != NULL; s = s->next)
            if (s->productId == productId && s->rackId == rackId) return true;
        return false;
    }

    // Module 2 rack allocation rule.
    RackStock* pickNearestRack(Product* p, const string& refLoc, int remaining,
                               bool needAll, PlanStop* pool, string& bestLoc) {
        RackStock* best = NULL;
        int bestDist = INF;
        int bestAvail = 0;
        for (RackStock* r = p->racks; r != NULL; r = r->next) {
            int avail = r->total - r->reserved;
            if (avail <= 0) continue;
            if (needAll && avail < remaining) continue;
            if (alreadyPlanned(pool, p->id, r->rackId)) continue;
            string loc = racks.getLocation(r->rackId);
            int d;
            if (loc == "" || !graph.shortestDistance(refLoc, loc, d)) continue;
            bool better = false;
            if (best == NULL || d < bestDist) better = true;
            else if (d == bestDist) {
                if (avail > bestAvail) better = true;
                else if (avail == bestAvail && r->rackId < best->rackId) better = true;
            }
            if (better) { best = r; bestDist = d; bestAvail = avail; bestLoc = loc; }
        }
        return best;
    }

    bool allocateProduct(Product* p, int qty, const string& refLoc, PlanStop*& pool) {
        int remaining = qty;
        while (remaining > 0) {
            string loc;
            RackStock* r = pickNearestRack(p, refLoc, remaining, true, pool, loc);
            if (r == NULL) r = pickNearestRack(p, refLoc, remaining, false, pool, loc);
            if (r == NULL) return false;
            int avail = r->total - r->reserved;
            int take = avail < remaining ? avail : remaining;
            PlanStop* s = new PlanStop(p->id, r->rackId, loc, take, p->weight);
            s->next = pool;
            pool = s;
            remaining -= take;
        }
        return true;
    }

    // Visit sequence: always the nearest remaining rack (tie -> smaller RackID)
    PlanStop* orderStops(PlanStop* pool, const string& startLoc) {
        PlanStop* ordered = NULL;
        PlanStop* tail = NULL;
        string current = startLoc;
        while (pool != NULL) {
            PlanStop* best = NULL;
            PlanStop* bestPrev = NULL;
            int bestDist = INF;
            PlanStop* prev = NULL;
            for (PlanStop* p = pool; p != NULL; prev = p, p = p->next) {
                int d;
                if (!graph.shortestDistance(current, p->locationId, d)) d = INF;
                if (best == NULL || d < bestDist ||
                    (d == bestDist && p->rackId < best->rackId)) {
                    best = p; bestPrev = prev; bestDist = d;
                }
            }
            if (bestPrev == NULL) pool = best->next;
            else bestPrev->next = best->next;
            best->next = NULL;
            if (ordered == NULL) ordered = best;
            else tail->next = best;
            tail = best;
            current = best->locationId;
        }
        return ordered;
    }

    bool buildTrips(Plan* plan, Robot* robot, PlanStop* ordered) {
        double capacity = robot->getCapacity();
        double rate = robot->batteryRate();
        string current = robot->getLocation();
        Trip* trip = NULL;
        Trip* lastTrip = NULL;
        PlanStop* lastStop = NULL;

        for (PlanStop* s = ordered; s != NULL; s = s->next) {
            int left = s->qty;
            while (left > 0) {
                if (trip == NULL) {
                    trip = new Trip(current);
                    if (lastTrip == NULL) plan->trips = trip;
                    else lastTrip->next = trip;
                    lastTrip = trip;
                    plan->tripCount++;
                    lastStop = NULL;
                }
                int fit = (int)((capacity - trip->weight + 0.0001) / s->unitWeight);
                if (fit <= 0) {                             // trip is full
                    if (trip->stops == NULL) return false;  // one unit is heavier than the robot capacity
                    if (!addPackingRoute(graph, trip, current, rate, capacity)) return false;
                    current = trip->packingId;
                    trip = NULL;
                    continue;
                }
                int take = left < fit ? left : fit;
                PlanStop* n = new PlanStop(s->productId, s->rackId, s->locationId, take, s->unitWeight);
                if (!graph.shortestPath(current, s->locationId, n->route)) { delete n; return false; }
                n->legBattery = calcLegBattery(n->route.dist, rate, trip->weight, capacity);
                trip->distance += n->route.dist;
                trip->battery += n->legBattery;
                trip->weight += take * s->unitWeight;
                if (lastStop == NULL) trip->stops = n;
                else lastStop->next = n;
                lastStop = n;
                left -= take;
                current = s->locationId;
            }
        }
        if (trip != NULL && !addPackingRoute(graph, trip, current, rate, capacity)) return false;
        return trip != NULL;
    }

    // Quantity that will be planned for one order item.
    // partial = true -> only what is available now (user chose to reserve the available quantity)
    int plannedQty(OrderItem* it, bool partial) {
        int remaining = it->qty - it->delivered;
        if (remaining <= 0) return 0;
        if (!partial) return remaining;
        Product* p = inventory.findProduct(it->productId);
        if (p == NULL) return 0;
        int avail = availableOf(p);
        return avail < remaining ? avail : remaining;
    }

    Plan* buildPlanForRobot(Order* order, Robot* robot, bool partial) {
        PlanStop* pool = NULL;
        for (OrderItem* it = order->items; it != NULL; it = it->next) {
            int q = plannedQty(it, partial);
            if (q <= 0) continue;
            Product* p = inventory.findProduct(it->productId);
            if (p == NULL || !allocateProduct(p, q, robot->getLocation(), pool)) {
                freeStopList(pool);
                return NULL;
            }
        }
        if (pool == NULL) return NULL;
        PlanStop* ordered = orderStops(pool, robot->getLocation());
        Plan* plan = new Plan(order->id, robot->getId());
        bool ok = buildTrips(plan, robot, ordered);
        freeStopList(ordered);                  // trips hold their own copies
        if (!ok) { freePlan(plan); return NULL; }
        for (Trip* t = plan->trips; t != NULL; t = t->next) {
            plan->totalDistance += t->distance;
            plan->totalBattery += t->battery;
        }
        return plan;
    }

    bool isBetter(Plan* p, Plan* best) {
        if (best == NULL) return true;
        if (p->tripCount != best->tripCount) return p->tripCount < best->tripCount;
        if (p->totalDistance != best->totalDistance) return p->totalDistance < best->totalDistance;
        return p->robotId < best->robotId;
    }

    // 0 = enough stock, 1 = shortage (reason filled), 2 = a product does not exist
    int checkStock(Order* order, string& reason) {
        int result = 0;
        for (OrderItem* it = order->items; it != NULL; it = it->next) {
            int remaining = it->qty - it->delivered;
            if (remaining <= 0) continue;
            Product* p = inventory.findProduct(it->productId);
            if (p == NULL) { reason = "Product " + it->productId + " does not exist."; return 2; }
            int available = availableOf(p);
            if (available < remaining) {
                if (result == 0)
                    reason = "Shortage of " + it->productId + " (needed " + to_string(remaining)
                             + ", available " + to_string(available) + ")";
                result = 1;
            }
        }
        return result;
    }

    // All-or-nothing reservation
    bool reserveAll(Plan* plan) {
        for (Trip* t = plan->trips; t != NULL; t = t->next)
            for (PlanStop* s = t->stops; s != NULL; s = s->next)
                if (!inventory.reserve(s->productId, s->rackId, plan->orderId, s->qty)) {
                    inventory.releaseAllForOrder(plan->orderId);    // undo everything reserved so far
                    return false;
                }
        return true;
    }

    string planForOrder(Order* order, bool partial) {
        double totalWeight = 0, heaviest = 0;
        for (OrderItem* it = order->items; it != NULL; it = it->next) {
            int q = plannedQty(it, partial);
            if (q <= 0) continue;
            Product* p = inventory.findProduct(it->productId);
            if (p == NULL) continue;
            totalWeight += q * p->weight;
            if (p->weight > heaviest) heaviest = p->weight;
        }

        int busy = 0, notEligible = 0, noRoute = 0, lowBattery = 0;
        Plan* best = NULL;
        for (int i = 0; i < fleet.getCount(); i++) {
            Robot* r = fleet.getAt(i);
            if (r->getStatus() != AVAILABLE) { busy++; continue; }
            if (!r->canCarry(totalWeight, heaviest) || heaviest > r->getCapacity()) { notEligible++; continue; }
            Plan* p = buildPlanForRobot(order, r, partial);
            if (p == NULL) { noRoute++; continue; }
            if (r->getBattery() < p->totalBattery + 10) {   // 10% safety reserve
                lowBattery++;
                freePlan(p);
                continue;
            }
            if (isBetter(p, best)) { if (best != NULL) freePlan(best); best = p; }
            else freePlan(p);
        }

        if (best == NULL) {
            cout << "\nNo robot can take order " << order->id << ". Reasons:\n"
                 << "  Not available (busy/charging/maintenance): " << busy << "\n"
                 << "  Not eligible or capacity too small: " << notEligible << "\n"
                 << "  No route to racks or packing station: " << noRoute << "\n"
                 << "  Battery too low for the plan + 10% reserve: " << lowBattery << "\n";
            if (lowBattery > 0) cout << "Suggestion: charge the robots (Module 7).\n";
            return "";
        }

        cout << "\n===== PICKING PLAN =====";
        displayPlan(best);
        if (partial) cout << "(Plan covers only the quantity that is available now.)\n";
        cout << "\n1. Confirm plan and reserve stock\n0. Reject plan\nChoice: ";
        int c = getChoice();
        if (c != 1) {
            freePlan(best);
            cout << "Plan rejected. Order status is unchanged.\n";
            return "";
        }
        if (!reserveAll(best)) {
            freePlan(best);
            cout << "Reservation failed. Nothing was reserved.\n";
            return "";
        }
        order->status = ORDER_RESERVED;
        Robot* robot = fleet.findRobot(best->robotId);
        robot->assignTask(order->id);
        order->status = ORDER_ASSIGNED;
        orders.removeFromQueue(order->id);      // it has left the pending queue
        plans.add(best);
        cout << "Order " << order->id << " assigned to robot " << best->robotId << ".\n";
        return order->id;
    }

    // Checks stock; on shortage reports it and lets the user choose (DS shortage rule).
    string tryOrder(Order* order, bool askUser) {
        string reason;
        int st = checkStock(order, reason);
        if (st == 0) return planForOrder(order, false);
        cout << "Order " << order->id << ": " << reason << "\n";
        if (st == 2) return "";
        if (!askUser) return "";
        cout << "1. Reserve only the available quantity\n0. Skip this order (stays Pending)\nChoice: ";
        if (getChoice() != 1) return "";
        bool any = false;
        for (OrderItem* it = order->items; it != NULL; it = it->next)
            if (plannedQty(it, true) > 0) any = true;
        if (!any) { cout << "Nothing is available for this order.\n"; return ""; }
        return planForOrder(order, true);
    }

public:
    PickingPlanner(InventoryTree& i, RackDirectory& rk, RobotFleet& f, Graph& g,
                   OrderManager& o, PlanList& p)
        : inventory(i), racks(rk), fleet(f), graph(g), orders(o), plans(p) {}

    // Takes the oldest eligible order from the queue. Orders with a shortage are
    // skipped and keep their queue position.
    string planNextOrder() {
        OrderQueueNode* q = orders.getFront();
        if (q == NULL) { cout << "No pending orders.\n"; return ""; }
        for (; q != NULL; q = q->next) {
            Order* order = orders.findOrder(q->orderId);
            if (order == NULL || order->status != ORDER_PENDING) continue;
            string reason;
            int st = checkStock(order, reason);
            if (st != 0) {
                cout << "Order " << order->id << " skipped: " << reason << "\n";
                cout << "1. Reserve only the available quantity for this order\n"
                     << "0. Skip and try the next order\nChoice: ";
                if (st == 1 && getChoice() == 1) {
                    bool any = false;
                    for (OrderItem* it = order->items; it != NULL; it = it->next)
                        if (plannedQty(it, true) > 0) any = true;
                    if (any) { cout << "Selected order: " << order->id << "\n"; return planForOrder(order, true); }
                    cout << "Nothing is available for this order.\n";
                }
                continue;
            }
            cout << "Selected order: " << order->id << "\n";
            return planForOrder(order, false);
        }
        cout << "No order could be processed right now.\n";
        return "";
    }

    // Plan one chosen order (Pending, or Partially Fulfilled for its remaining quantity)
    string planOrderById(const string& id) {
        Order* order = orders.findOrder(id);
        if (order == NULL) { cout << "Order not found.\n"; return ""; }
        if (order->status != ORDER_PENDING && order->status != ORDER_PARTIAL) {
            cout << "Only Pending or Partially Fulfilled orders can be planned (status: "
                 << orderStatusName(order->status) << ").\n";
            return "";
        }
        return tryOrder(order, true);
    }
};

// =====================================================================
//  MODULE 6: ORDER PICKING AND DELIVERY EXECUTION
//  Rule: validate everything FIRST, then change data.
// =====================================================================

class DeliveryExecutor {
    InventoryTree& inventory;
    RobotFleet& fleet;
    Graph& graph;
    OrderManager& orders;
    PlanList& plans;

    bool routeOpen(const Route& r) {
        for (int i = 0; i + 1 < r.len; i++)
            if (!graph.edgeOpen(r.nodes[i], r.nodes[i + 1])) return false;
        return true;
    }

    void executeTrip(Plan* plan) {
        Trip* trip = NULL;
        for (Trip* t = plan->trips; t != NULL; t = t->next)
            if (!t->done) { trip = t; break; }
        if (trip == NULL) { cout << "All trips are already done.\n"; return; }
        Robot* robot = fleet.findRobot(plan->robotId);
        if (robot == NULL) { cout << "Robot not found.\n"; return; }

        // ---------- VALIDATION (no data is changed here) ----------
        for (PlanStop* s = trip->stops; s != NULL; s = s->next) {
            if (s->collected) { cout << "Stop at " << s->rackId << " was already collected.\n"; return; }
            if (!routeOpen(s->route)) {
                cout << "A pathway on the route to " << s->rackId << " is blocked. Use Recalculate Route.\n";
                return;
            }
        }
        if (!routeOpen(trip->toPacking)) {
            cout << "A pathway to the packing station is blocked. Use Recalculate Route.\n";
            return;
        }
        if (robot->getBattery() < trip->battery + 10) {
            cout << "Battery too low: robot has " << fixed << setprecision(1) << robot->getBattery()
                 << "%, trip needs " << trip->battery << "% + 10% reserve. Charge the robot or cancel.\n";
            return;
        }
        if (trip->weight > robot->getCapacity() + 0.0001) {
            cout << "Trip weight is more than the robot capacity.\n";
            return;
        }
        for (PlanStop* s = trip->stops; s != NULL; s = s->next) {
            Product* p = inventory.findProduct(s->productId);
            RackStock* rs = (p != NULL) ? getRackStock(p, s->rackId) : NULL;
            if (rs == NULL || rs->total < s->qty || rs->reserved < s->qty) {
                cout << "Stock problem at rack " << s->rackId << " for " << s->productId << ".\n";
                return;
            }
        }

        // ---------- APPLY (all checks passed) ----------
        string orderId = plan->orderId;
        Order* order = orders.findOrder(orderId);
        for (PlanStop* s = trip->stops; s != NULL; s = s->next) {
            inventory.pickReserved(s->productId, s->rackId, orderId, s->qty);   // total and reserved decrease
            s->collected = true;
            orders.addDelivered(order, s->productId, s->qty);
        }
        robot->setLocation(trip->packingId);
        double newBattery = robot->getBattery() - trip->battery;
        robot->setBattery(newBattery < 0 ? 0 : newBattery);
        trip->done = true;
        cout << "Trip executed. Products delivered to packing station " << trip->packingId << ".\n";

        bool moreTrips = false;
        for (Trip* t = plan->trips; t != NULL; t = t->next)
            if (!t->done) moreTrips = true;

        if (orders.allDelivered(order)) {
            order->status = ORDER_COMPLETED;
            robot->releaseTask();
            plans.remove(orderId);          // do not use 'plan' after this
            cout << "Order " << orderId << " is COMPLETED. Robot released.\n";
        }
        else {
            order->status = ORDER_PARTIAL;
            if (!moreTrips) {               // plan finished but order not complete (partial reservation)
                robot->releaseTask();
                plans.remove(orderId);
                cout << "Plan finished. Order " << orderId << " is Partially Fulfilled. Robot released.\n"
                     << "Use Module 5 -> plan a specific order to deliver the rest when stock arrives.\n";
            }
            else cout << "Order " << orderId << " is Partially Fulfilled.\n";
        }
        if (robot->getBattery() < 20)
            cout << "Robot " << robot->getId() << " battery is below 20%: it needs charging (Module 7).\n";
    }

    // Runs Dijkstra again between the same stops (for trips not done yet)
    void recalculate(Plan* plan) {
        Robot* robot = fleet.findRobot(plan->robotId);
        if (robot == NULL) { cout << "Robot not found.\n"; return; }
        double capacity = robot->getCapacity();
        double rate = robot->batteryRate();
        string current = robot->getLocation();

        for (Trip* t = plan->trips; t != NULL; t = t->next) {
            if (t->done) continue;
            t->startLocation = current;
            t->distance = 0;
            t->battery = 0;
            double carried = 0;
            for (PlanStop* s = t->stops; s != NULL; s = s->next) {
                if (!graph.shortestPath(current, s->locationId, s->route)) {
                    cout << "Rack " << s->rackId << " at " << s->locationId
                         << " is now UNREACHABLE.\nChoose Cancel Assignment so the order can be replanned.\n";
                    return;
                }
                s->legBattery = calcLegBattery(s->route.dist, rate, carried, capacity);
                t->distance += s->route.dist;
                t->battery += s->legBattery;
                carried += s->qty * s->unitWeight;
                current = s->locationId;
            }
            t->weight = carried;
            if (!addPackingRoute(graph, t, current, rate, capacity)) {
                cout << "No packing station is reachable. Choose Cancel Assignment.\n";
                return;
            }
            current = t->packingId;
        }
        plan->totalDistance = 0;
        plan->totalBattery = 0;
        for (Trip* t = plan->trips; t != NULL; t = t->next) {
            plan->totalDistance += t->distance;
            plan->totalBattery += t->battery;
        }
        cout << "Routes recalculated.\n";
    }

    // Releases reservations not yet collected, frees the robot,
    // the order returns to the FRONT of the queue. Delivered items stay delivered.
    void cancelAssignment(Plan* plan) {
        string orderId = plan->orderId;
        for (Trip* t = plan->trips; t != NULL; t = t->next)
            for (PlanStop* s = t->stops; s != NULL; s = s->next)
                if (!s->collected)
                    inventory.release(s->productId, s->rackId, orderId, s->qty);
        Robot* robot = fleet.findRobot(plan->robotId);
        if (robot != NULL) robot->releaseTask();
        Order* order = orders.findOrder(orderId);
        if (order != NULL) {
            order->status = ORDER_PENDING;
            orders.enqueueFront(orderId);
        }
        plans.remove(orderId);
        cout << "Assignment cancelled. Order " << orderId << " is Pending again (front of queue).\n";
    }

public:
    DeliveryExecutor(InventoryTree& i, RobotFleet& f, Graph& g, OrderManager& o, PlanList& p)
        : inventory(i), fleet(f), graph(g), orders(o), plans(p) {}

    void run(const string& orderId) {
        int ch;
        do {
            Plan* plan = plans.find(orderId);
            if (plan == NULL) return;
            cout << "\n=====================================\n"
                 << " EXECUTE PICKING TASK\n"
                 << "=====================================";
            displayPlan(plan);
            cout << "\n1. Execute Trip\n2. Recalculate Route\n3. Cancel Assignment\n"
                 << "4. Back (keep assignment)\nChoice: ";
            ch = getChoice();
            if (ch == 1) executeTrip(plan);
            else if (ch == 2) recalculate(plan);
            else if (ch == 3) cancelAssignment(plan);
            else if (ch != 4 && ch != 0) cout << "Invalid choice.\n";
        } while (ch != 4 && ch != 3 && ch != 0);
    }

    void menu() {
        cout << "\n--- Assigned orders ---\n";
        plans.display();
        string id = ask("Enter Order ID to execute (0 to go back): ");
        if (id == "0" || id == "") return;
        if (plans.find(id) == NULL) { cout << "No assigned plan for this order.\n"; return; }
        run(id);
    }
};

// =====================================================================
//  ORDER CANCELLATION (Module 3 + 2 + 4 + 5/6 together)
// =====================================================================

void cancelOrderWorkflow(const string& id, OrderManager& orders, InventoryTree& inventory,
                         RobotFleet& fleet, PlanList& plans) {
    Order* o = orders.findOrder(id);
    if (o == NULL) { cout << "Order not found.\n"; return; }
    string reason;
    if (!orders.canCancel(o, reason)) { cout << "Cannot cancel: " << reason << "\n"; return; }
    inventory.releaseAllForOrder(id);               // every remaining reservation of this order
    Plan* p = plans.find(id);
    if (p != NULL) {
        Robot* r = fleet.findRobot(p->robotId);
        if (r != NULL) r->releaseTask();            // free the robot
        plans.remove(id);
    }
    orders.removeFromQueue(id);
    o->status = ORDER_CANCELLED;
    cout << "Order " << id << " cancelled. Reservations released and robot freed (if any).\n";
}

// =====================================================================
//  MENUS
// =====================================================================

void warehouseMenu(Graph& graph, UndoStack& undo) {
    int ch;
    do {
        cout << "\n===== MODULE 1: WAREHOUSE LAYOUT AND PATHWAYS =====\n"
             << "1. Display locations and connections\n2. Add location\n3. Add pathway\n"
             << "4. Remove pathway\n5. Block pathway\n6. Reopen pathway\n7. Search location\n"
             << "8. Check connectivity (BFS)\n9. Find shortest route (Dijkstra)\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) { graph.displayLocations(); graph.displayConnections(); }
        else if (ch == 2) {
            string id = ask("Location ID (L##): ");
            string type = ask("Type (RACK / PACKING / CHARGING): ");
            string name = ask("Name: ");
            if (!checkId(id, "L")) cout << "Invalid ID format (use L + digits).\n";
            else if (graph.hasLocation(id)) cout << "Location ID already exists.\n";
            else if (!Graph::validType(type)) cout << "Invalid type.\n";
            else if (name == "") cout << "Name cannot be empty.\n";
            else if (graph.addLocation(id, type, name)) cout << "Location added.\n";
        }
        else if (ch == 3) {
            string a = ask("First location ID: ");
            string b = ask("Second location ID: ");
            int d;
            if (!askInt("Distance (> 0): ", d)) continue;
            if (!graph.hasLocation(a) || !graph.hasLocation(b)) cout << "Both locations must exist.\n";
            else if (a == b) cout << "A pathway needs two different locations.\n";
            else if (d <= 0) cout << "Distance must be greater than 0.\n";
            else if (graph.pathStatus(a, b) != -1) cout << "This pathway already exists.\n";
            else if (graph.addPath(a, b, d, true)) cout << "Pathway added (OPEN).\n";
        }
        else if (ch == 4) {
            string a = ask("First location ID: ");
            string b = ask("Second location ID: ");
            if (graph.removePath(a, b)) cout << "Pathway removed from both adjacency lists.\n";
            else cout << "Pathway does not exist.\n";
        }
        else if (ch == 5) {
            string a = ask("First location ID: ");
            string b = ask("Second location ID: ");
            int st = graph.pathStatus(a, b);
            if (st == -1) cout << "Pathway does not exist.\n";
            else if (st == 0) cout << "Pathway is already blocked.\n";
            else {
                graph.setOpen(a, b, false);
                undo.recordBlock(a, b);             // reversible operation
                cout << "Pathway blocked (it can be undone from Module 8).\n";
            }
        }
        else if (ch == 6) {
            string a = ask("First location ID: ");
            string b = ask("Second location ID: ");
            int st = graph.pathStatus(a, b);
            if (st == -1) cout << "Pathway does not exist.\n";
            else if (st == 1) cout << "Pathway is already open.\n";
            else { graph.setOpen(a, b, true); cout << "Pathway reopened.\n"; }
        }
        else if (ch == 7) graph.displayLocation(ask("Location ID: "));
        else if (ch == 8) {
            string a = ask("Start location ID: ");
            string b = ask("End location ID: ");
            if (!graph.hasLocation(a) || !graph.hasLocation(b)) cout << "Start or end location does not exist.\n";
            else cout << a << " and " << b << (graph.connectedBFS(a, b) ? " ARE connected.\n" : " are NOT connected (blocked pathways ignored).\n");
        }
        else if (ch == 9) {
            string a = ask("Start location ID: ");
            string b = ask("End location ID: ");
            if (!graph.hasLocation(a) || !graph.hasLocation(b)) { cout << "Start or end location does not exist.\n"; continue; }
            Route r;
            if (graph.shortestPath(a, b, r)) {
                cout << "Shortest route: "; printRoute(r);
                cout << "\nTotal distance: " << r.dist << " units\n";
            }
            else cout << "No open route exists between " << a << " and " << b << ".\n";
        }
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void inventoryMenu(InventoryTree& tree, RackDirectory& racks, UndoStack& undo) {
    int ch;
    do {
        cout << "\n===== MODULE 2: PRODUCT INVENTORY AND RACKS =====\n"
             << "1. Add product\n2. Delete product\n3. Search product (racks, total, available)\n"
             << "4. Add rack to product\n5. Update rack quantity (manual adjustment)\n"
             << "6. Remove rack from product\n7. Display all products\n8. Display low-stock products\n"
             << "9. Display rack directory\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) {
            string id = ask("Product ID (P###): ");
            string name = ask("Product name (no spaces): ");
            double w; int level;
            if (!askDouble("Unit weight (kg): ", w)) continue;
            if (!askInt("Reorder level: ", level)) continue;
            if (tree.addProduct(id, name, w, level)) cout << "Product added.\n";
            else cout << "Rejected (bad ID, duplicate, or bad weight/level).\n";
        }
        else if (ch == 2) {
            if (tree.deleteProduct(ask("Product ID: "))) cout << "Product deleted (tree rebalanced).\n";
            else cout << "Rejected (not found, or a rack holds a reservation for it).\n";
        }
        else if (ch == 3) {
            Product* p = tree.findProduct(ask("Product ID: "));
            if (p != NULL) tree.displayProduct(p);
            else cout << "Product not found.\n";
        }
        else if (ch == 4) {
            string pid = ask("Product ID: ");
            string rid = ask("Rack ID: ");
            int q;
            if (!askInt("Quantity: ", q)) continue;
            if (!racks.exists(rid)) cout << "This rack is not in racks.txt.\n";
            else if (tree.addRack(pid, rid, q)) cout << "Rack added.\n";
            else cout << "Rejected (product missing, duplicate rack for this product, or negative quantity).\n";
        }
        else if (ch == 5) {
            string pid = ask("Product ID: ");
            string rid = ask("Rack ID: ");
            int q;
            if (!askInt("New total quantity: ", q)) continue;
            Product* p = tree.findProduct(pid);
            RackStock* rs = (p == NULL) ? NULL : getRackStock(p, rid);
            if (rs == NULL) { cout << "Product or rack entry not found.\n"; continue; }
            int old = rs->total;
            if (tree.updateQty(pid, rid, q)) {
                undo.recordQuantity(pid, rid, old, q);      // reversible operation
                cout << "Quantity updated (" << old << " -> " << q << "). It can be undone from Module 8.\n";
            }
            else cout << "Rejected (negative, or lower than the reserved quantity " << rs->reserved << ").\n";
        }
        else if (ch == 6) {
            string pid = ask("Product ID: ");
            string rid = ask("Rack ID: ");
            if (tree.removeRack(pid, rid)) cout << "Rack removed.\n";
            else cout << "Rejected (rack must exist with total=0 and reserved=0).\n";
        }
        else if (ch == 7) tree.displayAll();
        else if (ch == 8) tree.displayLowStock();
        else if (ch == 9) racks.display();
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void orderMenu(OrderManager& orders, InventoryTree& inventory, RobotFleet& fleet, PlanList& plans) {
    int ch;
    do {
        cout << "\n===== MODULE 3: CUSTOMER ORDERS =====\n"
             << "1. Create new order (and add products)\n2. Add products to an existing Pending order\n"
             << "3. Search order\n4. Display pending queue (front to rear)\n5. View front order and queue size\n"
             << "6. Cancel order\n7. Display completed orders\n8. Display partially fulfilled orders\n"
             << "9. Display all orders\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) {
            string id = ask("Order ID (O###): ");
            string cu = ask("Customer ID (CU##): ");
            string err;
            if (!orders.createOrder(id, cu, err)) { cout << err << "\n"; continue; }
            cout << "Order created and added to the pending queue (rear).\n";
            while (true) {
                string pid = ask("Product ID to add (empty line to finish): ");
                if (pid == "" ) break;
                int q;
                if (!askInt("Quantity: ", q)) continue;
                if (orders.addItem(orders.findOrder(id), pid, q, inventory, err)) cout << "Product added.\n";
                else cout << err << "\n";
            }
        }
        else if (ch == 2) {
            string id = ask("Order ID: ");
            Order* o = orders.findOrder(id);
            if (o == NULL) { cout << "Order not found.\n"; continue; }
            string err;
            while (true) {
                string pid = ask("Product ID to add (empty line to finish): ");
                if (pid == "") break;
                int q;
                if (!askInt("Quantity: ", q)) continue;
                if (orders.addItem(o, pid, q, inventory, err)) cout << "Product added.\n";
                else { cout << err << "\n"; if (o->status != ORDER_PENDING) break; }
            }
        }
        else if (ch == 3) {
            Order* o = orders.findOrder(ask("Order ID: "));
            if (o == NULL) cout << "Order not found.\n"; else orders.displayOne(o);
        }
        else if (ch == 4) orders.displayQueue();
        else if (ch == 5) orders.peek();
        else if (ch == 6) cancelOrderWorkflow(ask("Order ID to cancel: "), orders, inventory, fleet, plans);
        else if (ch == 7) orders.displayByStatus(ORDER_COMPLETED);
        else if (ch == 8) orders.displayByStatus(ORDER_PARTIAL);
        else if (ch == 9) orders.displayAll();
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void robotMenu(RobotFleet& fleet, UndoStack& undo, PlanList& plans, Graph& graph) {
    int ch;
    do {
        cout << "\n===== MODULE 4: ROBOT FLEET =====\n"
             << "1. Register robot\n2. Search robot\n3. Display all robots\n"
             << "4. Display available robots\n5. Update battery\n6. Assign robot to a manual task\n"
             << "7. Release robot\n8. Maintenance on/off\n9. Check robot eligibility\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) {
            string id = ask("Robot ID (RB##): ");
            string type = ask("Type (PICKER/CARRIER/HEAVYDUTY): ");
            string loc = ask("Location ID: ");
            double b, c;
            if (!askDouble("Battery (0-100): ", b)) continue;
            if (!askDouble("Capacity (kg): ", c)) continue;
            if (!graph.hasLocation(loc)) { cout << "Location does not exist.\n"; continue; }
            Robot* r = NULL;
            if (type == "PICKER") r = new Picker(id, loc, b, c);
            else if (type == "CARRIER") r = new Carrier(id, loc, b, c);
            else if (type == "HEAVYDUTY") r = new HeavyDuty(id, loc, b, c);
            if (r == NULL) cout << "Unknown robot type.\n";
            else if (fleet.addRobot(r)) cout << "Robot registered.\n";
            else cout << "Rejected (bad/duplicate ID, battery, or capacity outside the limit of this type).\n";
        }
        else if (ch == 2) {
            Robot* r = fleet.findRobot(ask("Robot ID: "));
            if (r != NULL) { fleet.printHeading(); r->display(); }
            else cout << "Robot not found.\n";
        }
        else if (ch == 3) fleet.showAll();
        else if (ch == 4) fleet.showAvailable();
        else if (ch == 5) {
            string id = ask("Robot ID: ");
            double b;
            if (!askDouble("New battery (0-100): ", b)) continue;
            if (fleet.updateBattery(id, b)) cout << "Battery updated.\n";
            else cout << "Rejected (robot missing, bad value, or robot is charging).\n";
        }
        else if (ch == 6) {
            string id = ask("Robot ID: ");
            string task = ask("Task ID: ");
            Robot* r = fleet.findRobot(id);
            if (r != NULL && r->assignTask(task)) cout << "Robot assigned.\n";
            else cout << "Rejected (robot missing, empty task, or robot is not Available).\n";
        }
        else if (ch == 7) {
            string id = ask("Robot ID: ");
            Robot* r = fleet.findRobot(id);
            if (r == NULL) cout << "Robot not found.\n";
            else if (plans.findByRobot(id) != NULL)
                cout << "This robot works on an order. Finish or cancel it in Module 6.\n";
            else if (r->releaseTask())
                cout << "Robot released. Status: " << statusName(r->getStatus())
                     << (r->getBattery() < 20 ? " (battery below 20%: needs charging)" : "") << "\n";
            else cout << "Rejected (robot has no task).\n";
        }
        else if (ch == 8) {
            string id = ask("Robot ID: ");
            int option;
            if (!askInt("1. Send to maintenance   2. Return from maintenance: ", option)) continue;
            Robot* r = fleet.findRobot(id);
            if (r == NULL) { cout << "Robot not found.\n"; continue; }
            Status old = r->getStatus();
            if (option == 1 && old == UNAVAILABLE) cout << "Robot is already in maintenance.\n";
            else if (option == 2 && old != UNAVAILABLE) cout << "Robot is not in maintenance.\n";
            else if ((option == 1 || option == 2) && r->setMaintenance(option == 1)) {
                undo.recordMaintenance(id, old);            // reversible operation
                cout << "Status updated to " << statusName(r->getStatus()) << ".\n";
            }
            else cout << "Rejected (robot has a task / is charging, or wrong option).\n";
        }
        else if (ch == 9) {
            string id = ask("Robot ID: ");
            double total, heaviest;
            if (!askDouble("Total order weight (kg): ", total)) continue;
            if (!askDouble("Heaviest single item (kg): ", heaviest)) continue;
            Robot* r = fleet.findRobot(id);
            if (r == NULL) cout << "Robot not found.\n";
            else if (r->canCarry(total, heaviest) && heaviest <= r->getCapacity())
                cout << "Robot is ELIGIBLE. Trips needed (by weight): "
                     << (int)((total + r->getCapacity() - 0.0001) / r->getCapacity()) << "\n";
            else cout << "Robot is NOT eligible for this order.\n";
        }
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void planMenu(PickingPlanner& planner, DeliveryExecutor& executor, OrderManager& orders) {
    int ch;
    do {
        cout << "\n===== MODULE 5: ROBOT ASSIGNMENT AND PICKING PLAN =====\n"
             << "1. Plan the oldest eligible pending order (queue front)\n"
             << "2. Plan a specific order (Pending or Partially Fulfilled)\n"
             << "3. Display pending queue\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1 || ch == 2) {
            string assigned = (ch == 1) ? planner.planNextOrder() : planner.planOrderById(ask("Order ID: "));
            if (assigned != "") {
                cout << "\n1. Execute now (Module 6)\n0. Execute later\nChoice: ";
                if (getChoice() == 1) executor.run(assigned);
            }
        }
        else if (ch == 3) orders.displayQueue();
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void chargingMenu(ChargingManager& cm) {
    int ch;
    do {
        cout << "\n===== MODULE 7: BATTERY AND CHARGING =====\n"
             << "1. Display charging stations and queues\n2. Show robots needing charging\n"
             << "3. Find nearest reachable station for a robot\n4. Check free slots of a station\n"
             << "5. Send robot to charge (start or join queue)\n6. Complete charging\n"
             << "7. Remove robot from waiting queue\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) cm.display();
        else if (ch == 2) cm.showLowBattery();
        else if (ch == 3) cm.showNearestStation(ask("Robot ID: "));
        else if (ch == 4) cm.checkSlot(ask("Station ID: "));
        else if (ch == 5) cm.requestCharging(ask("Robot ID: "));
        else if (ch == 6) cm.completeCharging(ask("Robot ID: "));
        else if (ch == 7) cm.removeFromQueue(ask("Robot ID: "));
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void undoMenu(UndoStack& undo) {
    int ch;
    do {
        cout << "\n===== MODULE 8: OPERATION HISTORY AND UNDO =====\n"
             << "1. Display most recent operation\n2. Display full history\n"
             << "3. Undo most recent operation\n4. Discard most recent entry\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) undo.peek();
        else if (ch == 2) undo.displayAll();
        else if (ch == 3) undo.undo();
        else if (ch == 4) undo.discardTop();
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

void reportsMenu(Graph& graph, InventoryTree& inventory, RackDirectory& racks, OrderManager& orders,
                 RobotFleet& fleet, ChargingManager& charging, PlanList& plans) {
    int ch;
    do {
        cout << "\n===== SYSTEM INFORMATION / REPORTS =====\n"
             << "1. Warehouse layout\n2. Inventory (all products)\n3. Low-stock products\n4. Rack directory\n"
             << "5. All orders\n6. Robots\n7. Charging stations\n8. Assigned plans\n0. Back\nChoice: ";
        ch = getChoice();
        if (ch == 1) { graph.displayLocations(); graph.displayConnections(); }
        else if (ch == 2) inventory.displayAll();
        else if (ch == 3) inventory.displayLowStock();
        else if (ch == 4) racks.display();
        else if (ch == 5) orders.displayAll();
        else if (ch == 6) fleet.showAll();
        else if (ch == 7) charging.display();
        else if (ch == 8) plans.display();
        else if (ch != 0) cout << "Invalid choice.\n";
    } while (ch != 0);
}

// =====================================================================
//  MAIN
// =====================================================================


// =====================================================================
//  SAMPLE DATA GENERATOR
//  Writes the sample input files to disk (only when the user agrees).
//  The program still LOADS everything from the files afterwards.
// =====================================================================

bool writeFile(const char* name, const char* text) {
    ofstream out(name);
    if (!out) return false;
    out << text;
    return true;
}

bool createSampleFiles() {
    bool ok = true;
    ok = writeFile("locations.txt",
        "LocationID,Type,Name\n"
        "L01,PACKING,Packing Station A\n"
        "L02,PACKING,Packing Station B\n"
        "L03,CHARGING,Charging Bay 1\n"
        "L04,CHARGING,Charging Bay 2\n"
        "L05,RACK,Rack Zone 1\n"
        "L06,RACK,Rack Zone 2\n"
        "L07,RACK,Rack Zone 3\n"
        "L08,RACK,Rack Zone 4\n"
        "L09,RACK,Rack Zone 5\n"
        "L10,RACK,Rack Zone 6\n"
        "L11,RACK,Rack Zone 7\n"
        "L12,RACK,Rack Zone 8\n"
        "L13,RACK,Rack Zone 9\n"
        "L14,RACK,Rack Zone 10\n"
        "L15,RACK,Spare Zone 11\n"
        "L16,RACK,Spare Zone 12\n"
        "") && ok;
    ok = writeFile("pathways.txt",
        "LocationID1,LocationID2,Distance,Status\n"
        "L01,L03,3,OPEN\n"
        "L01,L05,4,OPEN\n"
        "L01,L06,6,OPEN\n"
        "L02,L04,3,OPEN\n"
        "L02,L10,5,OPEN\n"
        "L02,L09,7,OPEN\n"
        "L03,L05,5,OPEN\n"
        "L05,L06,3,OPEN\n"
        "L05,L07,5,OPEN\n"
        "L06,L08,4,OPEN\n"
        "L07,L08,2,OPEN\n"
        "L07,L09,6,OPEN\n"
        "L07,L12,7,BLOCKED\n"
        "L08,L10,5,OPEN\n"
        "L09,L10,3,OPEN\n"
        "L09,L11,4,OPEN\n"
        "L10,L12,4,OPEN\n"
        "L11,L12,2,OPEN\n"
        "L11,L13,5,OPEN\n"
        "L12,L14,3,OPEN\n"
        "L13,L14,4,OPEN\n"
        "L13,L15,3,OPEN\n"
        "L14,L16,5,OPEN\n"
        "L15,L16,2,OPEN\n"
        "L04,L12,9,OPEN\n"
        "") && ok;
    ok = writeFile("racks.txt",
        "RackID,LocationID\n"
        "RK01,L05\n"
        "RK02,L06\n"
        "RK03,L07\n"
        "RK04,L08\n"
        "RK05,L09\n"
        "RK06,L10\n"
        "RK07,L11\n"
        "RK08,L12\n"
        "RK09,L13\n"
        "RK10,L14\n"
        "") && ok;
    ok = writeFile("products.txt",
        "ProductID,Name,UnitWeight,ReorderLevel\n"
        "P101,Steel_Bolt,0.5,40\n"
        "P102,Hex_Nut,0.3,30\n"
        "P103,Wrench_Set,3.0,10\n"
        "P104,Power_Drill,4.5,8\n"
        "P105,Safety_Helmet,1.2,15\n"
        "P106,Toolbox,6.0,5\n"
        "P107,Cable_Roll,8.0,6\n"
        "P108,Paint_Can,12.0,4\n"
        "P109,Welding_Mask,2.0,5\n"
        "P110,Motor_Unit,25.0,2\n"
        "") && ok;
    ok = writeFile("inventory.txt",
        "ProductID,RackID,TotalQuantity\n"
        "P101,RK01,60\n"
        "P101,RK03,40\n"
        "P102,RK01,50\n"
        "P102,RK05,30\n"
        "P103,RK02,12\n"
        "P103,RK04,8\n"
        "P104,RK04,10\n"
        "P105,RK06,20\n"
        "P105,RK07,15\n"
        "P106,RK07,6\n"
        "P107,RK08,8\n"
        "P107,RK09,5\n"
        "P108,RK10,8\n"
        "P108,RK09,6\n"
        "P109,RK02,6\n"
        "P110,RK10,3\n"
        "") && ok;
    ok = writeFile("robots.txt",
        "RobotID,Type,LocationID,Battery,Capacity\n"
        "RB01,PICKER,L01,90,15\n"
        "RB02,PICKER,L02,85,12\n"
        "RB03,CARRIER,L05,100,30\n"
        "RB04,CARRIER,L03,18,25\n"
        "RB05,HEAVYDUTY,L02,95,60\n"
        "") && ok;
    ok = writeFile("chargers.txt",
        "ChargerID,LocationID,NumberOfSlots\n"
        "C01,L03,2\n"
        "C02,L04,1\n"
        "") && ok;
    ok = writeFile("orders.txt",
        "OrderID,CustomerID,ProductID,Qty,ProductID,Qty\n"
        "O101,CU01,P101,10,P102,5\n"
        "O102,CU02,P103,2,P105,3\n"
        "O103,CU03,P104,2,P106,1\n"
        "O104,CU04,P107,3,P109,2\n"
        "O105,CU05,P110,1\n"
        "O106,CU06,P109,10\n"
        "O107,CU07,P108,7\n"
        "O108,CU08,P101,20,P103,6\n"
        "O109,CU09,P105,10,P102,10\n"
        "O110,CU10,P106,1,P104,3\n"
        "") && ok;
    return ok;
}

int main() {
    // If no data file exists, offer to create the sample dataset (single-file use)
    {
        ifstream probe("locations.txt");
        if (!probe) {
            cout << "Data files were not found in this folder.\n"
                 << "1. Create the sample data files here\n0. Continue without them\nChoice: ";
            if (getChoice() == 1) {
                if (createSampleFiles()) cout << "Sample data files created.\n";
                else cout << "Could not write the files (check folder permissions).\n";
            }
        }
    }
    // ONE shared system state
    Graph graph;                        // Module 1
    InventoryTree inventory;            // Module 2
    RackDirectory racks;                // Module 2
    OrderManager orders;                // Module 3
    RobotFleet fleet;                   // Module 4
    PlanList plans;                     // Modules 5 and 6
    ChargingManager charging(fleet, graph);     // Module 7
    UndoStack undo(graph, inventory, fleet);    // Module 8
    PickingPlanner planner(inventory, racks, fleet, graph, orders, plans);
    DeliveryExecutor executor(inventory, fleet, graph, orders, plans);

    cout << "Loading data files...\n";
    if (!graph.loadLocations("locations.txt")) cout << "  ERROR: locations.txt not found. Routes will not work.\n";
    if (!graph.loadPaths("pathways.txt")) cout << "  ERROR: pathways.txt not found. Routes will not work.\n";
    if (!loadInventoryFiles(inventory, racks, graph)) cout << "  WARNING: no products loaded.\n";
    if (!fleet.load("robots.txt", graph)) cout << "  ERROR: robots.txt not found.\n";
    if (!charging.load("chargers.txt")) cout << "  ERROR: chargers.txt not found.\n";
    if (!orders.load("orders.txt", inventory)) cout << "  ERROR: orders.txt not found.\n";

    int choice;
    do {
        cout << "\n============================================\n"
             << "     INTELLIGENT WAREHOUSE MANAGEMENT SYSTEM\n"
             << "============================================\n"
             << "1. Warehouse Layout and Pathway Management\n"
             << "2. Product Inventory and Storage Racks\n"
             << "3. Customer Order Management\n"
             << "4. Robot Fleet Management\n"
             << "5. Robot Assignment and Picking Plan Generation\n"
             << "6. Order Picking and Delivery Execution\n"
             << "7. Robot Battery and Charging Management\n"
             << "8. Operation History and Undo\n"
             << "9. System Information / Reports\n"
             << "0. Exit\nChoice: ";
        choice = getChoice();
        if (choice == 1) warehouseMenu(graph, undo);
        else if (choice == 2) inventoryMenu(inventory, racks, undo);
        else if (choice == 3) orderMenu(orders, inventory, fleet, plans);
        else if (choice == 4) robotMenu(fleet, undo, plans, graph);
        else if (choice == 5) planMenu(planner, executor, orders);
        else if (choice == 6) executor.menu();
        else if (choice == 7) chargingMenu(charging);
        else if (choice == 8) undoMenu(undo);
        else if (choice == 9) reportsMenu(graph, inventory, racks, orders, fleet, charging, plans);
        else if (choice != 0) cout << "Invalid choice. Please enter 0-9.\n";
    } while (choice != 0);

    cout << "Program closed.\n";
    system("pause");
    return 0;
}