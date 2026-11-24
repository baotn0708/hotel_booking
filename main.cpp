// Quản lý đặt phòng khách sạn và các cấu trúc dữ liệu.
// Bien dich: c++ -std=c++17 -Wall -Wextra -pedantic main.cpp -o hotel
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <climits>

constexpr int FLOORS = 3;
constexpr int ROOMS_PER_FLOOR = 6;
constexpr int MAX_PENDING = 512;
constexpr int MAX_BOOKINGS = 10000;
constexpr long long MAX_PRICE = 1000000000LL;

struct Room { int id, floor, type; long long price; };
struct Booking {
    int id, roomId;
    char guest[81], phone[21];
    int checkIn, checkOut;
    bool active;
    Booking* next;
};
struct WaitRequest {
    int id;
    char guest[81], phone[21];
    int checkIn, checkOut, type;
    long long maxPrice;
    int priority;
    long long sequence;
};
struct ServiceRequest {
    int id, roomId;
    char kind[41], note[161];
    int urgency;
    long long sequence;
};
struct Result { bool ok; int id; char message[256]; };

static Result result(bool ok, const char* text, int id = 0) {
    Result r = {ok, id, {0}};
    std::snprintf(r.message, sizeof(r.message), "%s", text);
    return r;
}

static bool leapYear(int y) { return y % 400 == 0 || (y % 4 == 0 && y % 100 != 0); }
static int monthDays(int y, int m) {
    const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m - 1] + (m == 2 && leapYear(y) ? 1 : 0);
}

// Ngay la so ngay tinh tu 2000-01-01. Chuoi vao phai dung YYYY-MM-DD.
bool parseDate(const char* text, int& value) {
    if (!text || std::strlen(text) != 10 || text[4] != '-' || text[7] != '-') return false;
    for (int i = 0; i < 10; ++i)
        if (i != 4 && i != 7 && (text[i] < '0' || text[i] > '9')) return false;
    const int y = (text[0]-'0')*1000 + (text[1]-'0')*100 + (text[2]-'0')*10 + text[3]-'0';
    const int m = (text[5]-'0')*10 + text[6]-'0';
    const int d = (text[8]-'0')*10 + text[9]-'0';
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1 || d > monthDays(y,m)) return false;
    value = 0;
    for (int a = 2000; a < y; ++a) value += leapYear(a) ? 366 : 365;
    for (int a = 1; a < m; ++a) value += monthDays(y,a);
    value += d - 1;
    return true;
}

static bool validDay(int value) { return value >= 0 && value <= 36889; } // 2100-12-31
static bool validInterval(int a, int b) { return validDay(a) && validDay(b) && a < b; }

void formatDate(int value, char* out) {
    if (!validDay(value)) { std::memcpy(out, "----------", 11); return; }
    int y = 2000, m = 1;
    while (value >= (leapYear(y) ? 366 : 365)) {
        value -= leapYear(y) ? 366 : 365;
        ++y;
    }
    while (value >= monthDays(y,m)) {
        value -= monthDays(y,m);
        ++m;
    }
    std::snprintf(out, 11, "%04d-%02d-%02d", y, m, value + 1);
}

const char* typeName(int type) {
    return type == 1 ? "Standard" : type == 2 ? "Deluxe" : type == 3 ? "Suite" : "Tat ca";
}

static bool validText(const char* s, int maxBytes, bool allowEmpty = false) {
    if (!s) return false;
    const size_t n = std::strlen(s);
    if (n > static_cast<size_t>(maxBytes)) return false;
    bool visible = false;
    for (size_t i = 0; i < n;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 32 || c == 127) return false;
        if (c != ' ') visible = true;
        if (c < 128) { ++i; continue; }
        // Kiem tra UTF-8 nghiem ngat de chuoi terminal/snapshot/API luon hop le.
        // Cam byte dau sai, ma hoa dai hon can thiet, surrogate va > U+10FFFF.
        int bytes = 0;
        unsigned int codePoint = 0, minimum = 0;
        if (c >= 0xC2 && c <= 0xDF) { bytes = 2; codePoint = c & 0x1F; minimum = 0x80; }
        else if (c >= 0xE0 && c <= 0xEF) { bytes = 3; codePoint = c & 0x0F; minimum = 0x800; }
        else if (c >= 0xF0 && c <= 0xF4) { bytes = 4; codePoint = c & 0x07; minimum = 0x10000; }
        else return false;
        if (i + static_cast<size_t>(bytes) > n) return false;
        for (int j = 1; j < bytes; ++j) {
            const unsigned char next = static_cast<unsigned char>(s[i + j]);
            if ((next & 0xC0) != 0x80) return false;
            codePoint = (codePoint << 6) | (next & 0x3F);
        }
        if (codePoint < minimum || codePoint > 0x10FFFF ||
            (codePoint >= 0xD800 && codePoint <= 0xDFFF)) return false;
        i += static_cast<size_t>(bytes);
    }
    return visible || (allowEmpty && n == 0);
}
static bool validGuest(const char* guest, const char* phone) {
    if (!validText(guest,80) || !validText(phone,20) || std::strlen(phone) < 3) return false;
    int digits = 0;
    for (int i = 0; phone[i]; ++i) {
        if (phone[i] >= '0' && phone[i] <= '9') ++digits;
        else if (phone[i] != '+' && phone[i] != '-' && phone[i] != ' ') return false;
    }
    return digits >= 3;
}

// BST theo (ngày nhận, ID). maxOut giúp loại các nhánh không giao với khoảng cần tìm.
struct BookingNode { Booking* booking; int maxOut; BookingNode *left, *right; };
static int maxInt(int a, int b) { return a > b ? a : b; }
static void refresh(BookingNode* node) {
    if (!node) return;
    node->maxOut = node->booking->checkOut;
    if (node->left) node->maxOut = maxInt(node->maxOut, node->left->maxOut);
    if (node->right) node->maxOut = maxInt(node->maxOut, node->right->maxOut);
}
static bool bookingLess(const Booking* a, const Booking* b) {
    return a->checkIn < b->checkIn || (a->checkIn == b->checkIn && a->id < b->id);
}
static BookingNode* insertBookingNode(BookingNode* node, Booking* booking) {
    if (!node) return new BookingNode{booking, booking->checkOut, nullptr, nullptr};
    if (bookingLess(booking,node->booking)) node->left = insertBookingNode(node->left,booking);
    else node->right = insertBookingNode(node->right,booking);
    refresh(node);
    return node;
}
static BookingNode* eraseBookingNode(BookingNode* node, Booking* booking) {
    if (!node) return nullptr;
    if (bookingLess(booking,node->booking)) node->left = eraseBookingNode(node->left,booking);
    else if (bookingLess(node->booking,booking)) node->right = eraseBookingNode(node->right,booking);
    else {
        if (!node->left || !node->right) {
            BookingNode* remaining = node->left ? node->left : node->right;
            delete node;
            return remaining;
        }
        BookingNode* successor = node->right;
        while (successor->left) successor = successor->left;
        node->booking = successor->booking;
        node->right = eraseBookingNode(node->right,successor->booking);
    }
    refresh(node);
    return node;
}
static bool intersects(BookingNode* node, int start, int end) {
    if (!node || node->maxOut <= start) return false;
    if (node->left && intersects(node->left,start,end)) return true;
    const Booking* b = node->booking;
    // Khoang nua mo [nhan, tra): ngay tra cua A co the la ngay nhan cua B.
    if (b->checkIn < end && start < b->checkOut) return true;
    if (b->checkIn >= end) return false;
    return intersects(node->right,start,end);
}
static void clearTree(BookingNode* node) {
    if (!node) return;
    clearTree(node->left); clearTree(node->right); delete node;
}

struct WaitNode { WaitRequest value; WaitNode* next; };
struct CancelNode { Booking* booking; CancelNode* next; };

// Hai max-heap tu cai dat tren mang, on dinh: uu tien bang nhau thi den truoc ra truoc.
static bool higher(const WaitRequest& a, const WaitRequest& b) {
    return a.priority > b.priority || (a.priority == b.priority && a.sequence < b.sequence);
}
static bool higher(const ServiceRequest& a, const ServiceRequest& b) {
    return a.urgency > b.urgency || (a.urgency == b.urgency && a.sequence < b.sequence);
}
template<typename T> static void heapPush(T* a, int& n, const T& value) {
    int i = n++;
    a[i] = value;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (!higher(a[i],a[p])) break;
        T tmp = a[i]; a[i] = a[p]; a[p] = tmp;
        i = p;
    }
}
template<typename T> static T heapPop(T* a, int& n) {
    const T top = a[0];
    a[0] = a[--n];
    int i = 0;
    while (true) {
        int best = i, l = i*2+1, r = l+1;
        if (l < n && higher(a[l],a[best])) best = l;
        if (r < n && higher(a[r],a[best])) best = r;
        if (best == i) break;
        T tmp = a[i]; a[i] = a[best]; a[best] = tmp;
        i = best;
    }
    return top;
}

// Merge sort tu cai dat tren mang con tro. Sap theo (loai, gia, ma) de binary search.
static bool roomLess(const Room* a, const Room* b) {
    if (a->type != b->type) return a->type < b->type;
    if (a->price != b->price) return a->price < b->price;
    return a->id < b->id;
}
static void sortRooms(Room** a, Room** temp, int lo, int hi) {
    if (hi-lo < 2) return;
    const int mid = (lo+hi)/2;
    sortRooms(a,temp,lo,mid); sortRooms(a,temp,mid,hi);
    int i=lo, j=mid, k=lo;
    while (i<mid || j<hi) temp[k++] = j>=hi || (i<mid && roomLess(a[i],a[j])) ? a[i++] : a[j++];
    for (i=lo; i<hi; ++i) a[i]=temp[i];
}
static int lowerRoom(Room** a, int n, int type, long long price) {
    int lo=0, hi=n;
    while (lo<hi) {
        const int mid=(lo+hi)/2;
        if (a[mid]->type < type || (a[mid]->type == type && a[mid]->price < price)) lo=mid+1;
        else hi=mid;
    }
    return lo;
}


#ifndef HOTEL_NO_MAIN
int main() {
 ServiceRequest a[MAX_PENDING]{};int n=0;
 ServiceRequest s={};s.id=1;s.urgency=1;s.sequence=1;heapPush(a,n,s);
 s.id=2;s.urgency=5;s.sequence=2;heapPush(a,n,s);
 s.id=3;s.urgency=5;s.sequence=3;heapPush(a,n,s);
 while(n)std::printf("%d\n",heapPop(a,n).id);
 return 0;
}
#endif
