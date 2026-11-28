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

class Hotel {
public:
    Room rooms[FLOORS][ROOMS_PER_FLOOR];
    Booking* bookingHead;

    Hotel() : bookingHead(nullptr), ordinaryHead(nullptr), ordinaryTail(nullptr),
              cancelTop(nullptr), vipCount(0), ordinaryCount(0), serviceCount(0),
              bookingCount(0), nextBooking(1), nextWait(1), nextService(1), nextSequence(1) {
        for (int f=0; f<FLOORS; ++f) for (int r=0; r<ROOMS_PER_FLOOR; ++r) {
            const int type = r/2+1;
            const long long base = type == 1 ? 650000 : type == 2 ? 950000 : 1500000;
            rooms[f][r] = {(f+1)*100+r+1, f+1, type, base + f*50000 + (r%2)*50000};
            trees[f][r] = nullptr;
        }
    }
    Hotel(const Hotel&) = delete;
    Hotel& operator=(const Hotel&) = delete;
    ~Hotel() {
        for (int f=0; f<FLOORS; ++f) for (int r=0; r<ROOMS_PER_FLOOR; ++r) clearTree(trees[f][r]);
        while (bookingHead) { Booking* b=bookingHead; bookingHead=b->next; delete b; }
        while (ordinaryHead) { WaitNode* n=ordinaryHead; ordinaryHead=n->next; delete n; }
        while (cancelTop) { CancelNode* n=cancelTop; cancelTop=n->next; delete n; }
    }

    Room* findRoom(int id) {
        const int f=id/100-1, r=id%100-1;
        return f>=0 && f<FLOORS && r>=0 && r<ROOMS_PER_FLOOR ? &rooms[f][r] : nullptr;
    }
    Booking* findBooking(int id) {
        for (Booking* b=bookingHead; b; b=b->next) if (b->id==id) return b;
        return nullptr;
    }
    bool available(int id, int in, int out) {
        Room* room=findRoom(id);
        return room && validInterval(in,out) && !intersects(trees[room->floor-1][id%100-1],in,out);
    }

    int queryRooms(int in, int out, int type, long long minPrice, long long maxPrice,
                   bool descending, Room** output, int capacity) {
        if (!validInterval(in,out) || type<0 || type>3 || minPrice<0 || maxPrice<minPrice || !output || capacity<=0) return 0;
        Room* sorted[FLOORS*ROOMS_PER_FLOOR]; Room* temp[FLOORS*ROOMS_PER_FLOOR];
        int n=0, count=0;
        for (int f=0; f<FLOORS; ++f) for (int r=0; r<ROOMS_PER_FLOOR; ++r) sorted[n++]=&rooms[f][r];
        sortRooms(sorted,temp,0,n);
        for (int t=(type ? type : 1); t<=(type ? type : 3); ++t) {
            const int first=lowerRoom(sorted,n,t,minPrice);
            const int last=maxPrice==LLONG_MAX ? lowerRoom(sorted,n,t+1,0) : lowerRoom(sorted,n,t,maxPrice+1);
            for (int i=first; i<last; ++i)
                if (available(sorted[i]->id,in,out) && count<FLOORS*ROOMS_PER_FLOOR) temp[count++]=sorted[i];
        }
        // Ket qua cuoi sap theo gia tren tat ca loai, hoa gia theo ma phong.
        for (int i=1; i<count; ++i) {
            Room* value=temp[i]; int j=i-1;
            while (j>=0 && (descending ? temp[j]->price<value->price : temp[j]->price>value->price)) {
                temp[j+1]=temp[j]; --j;
            }
            temp[j+1]=value;
        }
        const int copied=count<capacity ? count : capacity;
        for (int i=0; i<copied; ++i) output[i]=temp[i];
        return copied;
    }

    Result book(int roomId, const char* guest, const char* phone, int in, int out) {
        if (!findRoom(roomId)) return result(false,"Khong tim thay phong.");
        if (!validGuest(guest,phone)) return result(false,"Ten khach 1..80 byte; dien thoai 3..20 ky tu, it nhat 3 chu so.");
        if (!validInterval(in,out)) return result(false,"Ngay khong hop le: 2000..2100, ngay tra phai sau ngay nhan.");
        if (!available(roomId,in,out)) return result(false,"Phong da duoc dat trong khoang ngay nay.");
        if (bookingCount>=MAX_BOOKINGS || nextBooking==INT_MAX) return result(false,"Da dat gioi han luu tru lich su.");
        Booking* b=new Booking{};
        b->id=nextBooking++; b->roomId=roomId;
        std::strcpy(b->guest,guest); std::strcpy(b->phone,phone);
        b->checkIn=in; b->checkOut=out; b->active=true;
        b->next=bookingHead; bookingHead=b; ++bookingCount;
        BookingNode*& root=trees[roomId/100-1][roomId%100-1];
        root=insertBookingNode(root,b);
        return result(true,"Dat phong thanh cong.",b->id);
    }
    Result cancel(int id) {
        Booking* b=findBooking(id);
        if (!b || !b->active) return result(false,"Ma dat phong khong ton tai hoac da huy.");
        cancelTop=new CancelNode{b,cancelTop};
        BookingNode*& root=trees[b->roomId/100-1][b->roomId%100-1];
        root=eraseBookingNode(root,b); b->active=false;
        return result(true,"Da huy. Co the hoan tac hoac xu ly danh sach cho.",id);
    }
    Result undo() {
        if (!cancelTop) return result(false,"Stack hoan tac dang rong.");
        Booking* b=cancelTop->booking;
        if (!available(b->roomId,b->checkIn,b->checkOut)) return result(false,"Khong the hoan tac: phong da co lich dat giao nhau. Stack duoc giu nguyen.");
        BookingNode*& root=trees[b->roomId/100-1][b->roomId%100-1];
        root=insertBookingNode(root,b); b->active=true;
        CancelNode* old=cancelTop; cancelTop=old->next; delete old;
        return result(true,"Da khoi phuc luot dat bi huy gan nhat.",b->id);
    }
    int undoBookingId() const { return cancelTop ? cancelTop->booking->id : 0; }

    Result enqueueWait(const char* guest, const char* phone, int in, int out, int type,
                       long long maxPrice, int priority) {
        if (!validGuest(guest,phone) || !validInterval(in,out) || type<0 || type>3 || maxPrice<0 || maxPrice>MAX_PRICE || priority<0 || priority>5)
            return result(false,"Thong tin cho khong hop le (uu tien 0..5, gia 0..1 ty).");
        Room* matches[FLOORS*ROOMS_PER_FLOOR];
        if (queryRooms(in,out,type,0,maxPrice,false,matches,FLOORS*ROOMS_PER_FLOOR)>0)
            return result(false,"Van con phong phu hop. Hay dat phong truc tiep.");
        if (ordinaryCount+vipCount>=MAX_PENDING || nextWait==INT_MAX || nextSequence==LLONG_MAX)
            return result(false,"Danh sach cho da day.");
        WaitRequest w={}; w.id=nextWait++; std::strcpy(w.guest,guest); std::strcpy(w.phone,phone);
        w.checkIn=in; w.checkOut=out; w.type=type; w.maxPrice=maxPrice; w.priority=priority; w.sequence=nextSequence++;
        pushWaiting(w);
        return result(true,priority ? "Da them vao hang cho VIP." : "Da them vao hang cho FIFO.",w.id);
    }
    int copyWaits(WaitRequest* out, int capacity) const {
        if (!out || capacity<=0) return 0;
        WaitRequest copy[MAX_PENDING]; int n=vipCount, count=0;
        for (int i=0; i<n; ++i) copy[i]=vipHeap[i];
        while (n && count<capacity) out[count++]=heapPop(copy,n);
        for (WaitNode* w=ordinaryHead; w && count<capacity; w=w->next) out[count++]=w->value;
        return count;
    }
    Result removeWait(int id) {
        for (int i=0; i<vipCount; ++i) if (vipHeap[i].id==id) {
            WaitRequest saved[MAX_PENDING]; int n=0;
            for (int j=0; j<vipCount; ++j) if (j!=i) saved[n++]=vipHeap[j];
            vipCount=0;
            for (int j=0; j<n; ++j) heapPush(vipHeap,vipCount,saved[j]);
            return result(true,"Da xoa yeu cau cho VIP.",id);
        }
        WaitNode* prev=nullptr;
        for (WaitNode* n=ordinaryHead; n; prev=n,n=n->next) if (n->value.id==id) {
            if (prev) prev->next=n->next; else ordinaryHead=n->next;
            if (ordinaryTail==n) ordinaryTail=prev;
            delete n; --ordinaryCount;
            return result(true,"Da xoa yeu cau cho.",id);
        }
        return result(false,"Khong tim thay yeu cau cho.");
    }
    Result processWaitlist() {
        WaitRequest requests[MAX_PENDING]; const int n=copyWaits(requests,MAX_PENDING);
        int allocated=0;
        for (int i=0; i<n; ++i) {
            WaitRequest& w=requests[i]; Room* found[FLOORS*ROOMS_PER_FLOOR];
            if (!queryRooms(w.checkIn,w.checkOut,w.type,0,w.maxPrice,false,found,FLOORS*ROOMS_PER_FLOOR)) continue;
            Result r=book(found[0]->id,w.guest,w.phone,w.checkIn,w.checkOut);
            if (r.ok) { removeWait(w.id); ++allocated; }
        }
        Result r=result(true,"",allocated);
        std::snprintf(r.message,sizeof(r.message),"Da xep phong cho %d/%d yeu cau; giu nguyen thu tu nhung yeu cau chua phu hop.",allocated,n);
        return r;
    }
    Result requestService(int roomId, const char* kind, const char* note, int urgency) {
        if (!findRoom(roomId) || !validText(kind,40) || (std::strcmp(kind,"cleaning") && std::strcmp(kind,"food") && std::strcmp(kind,"other")) || !validText(note,160,true) || urgency<1 || urgency>5)
            return result(false,"Dich vu khong hop le: phong, loai cleaning/food/other, ghi chu <=160 byte, do khan 1..5.");
        if (serviceCount>=MAX_PENDING || nextService==INT_MAX || nextSequence==LLONG_MAX)
            return result(false,"Hang doi dich vu da day.");
        ServiceRequest s={}; s.id=nextService++; s.roomId=roomId; s.urgency=urgency; s.sequence=nextSequence++;
        std::strcpy(s.kind,kind); std::strcpy(s.note,note);
        heapPush(serviceHeap,serviceCount,s);
        return result(true,"Da them yeu cau dich vu.",s.id);
    }
    Result processService() {
        if (!serviceCount) return result(false,"Hang doi dich vu dang rong.");
        ServiceRequest s=heapPop(serviceHeap,serviceCount);
        Result r=result(true,"",s.id);
        std::snprintf(r.message,sizeof(r.message),"Da hoan thanh dich vu #%d, phong %d (%s), do khan %d.",s.id,s.roomId,s.kind,s.urgency);
        return r;
    }
    int copyServices(ServiceRequest* out, int capacity) const {
        if (!out || capacity<=0) return 0;
        ServiceRequest copy[MAX_PENDING]; int n=serviceCount, count=0;
        for (int i=0; i<n; ++i) copy[i]=serviceHeap[i];
        while (n && count<capacity) out[count++]=heapPop(copy,n);
        return count;
    }
    Result save(const char* path);
    Result load(const char* path);

    // Quan sat cau truc hien tai; khong thay doi quyen so huu hay nghiep vu.
    const BookingNode* inspectTree(int roomId) const {
        int f=roomId/100-1, r=roomId%100-1;
        return f>=0 && f<FLOORS && r>=0 && r<ROOMS_PER_FLOOR ? trees[f][r] : nullptr;
    }
    const WaitNode* inspectQueue() const { return ordinaryHead; }
    const CancelNode* inspectStack() const { return cancelTop; }
    const WaitRequest* inspectVIP(int& count) const { count=vipCount; return vipHeap; }
    const ServiceRequest* inspectServices(int& count) const { count=serviceCount; return serviceHeap; }

private:
    BookingNode* trees[FLOORS][ROOMS_PER_FLOOR];
    WaitNode *ordinaryHead, *ordinaryTail;
    CancelNode* cancelTop;
    WaitRequest vipHeap[MAX_PENDING]{};
    ServiceRequest serviceHeap[MAX_PENDING]{};
    int vipCount, ordinaryCount, serviceCount, bookingCount;
    int nextBooking, nextWait, nextService;
    long long nextSequence;

    void pushWaiting(const WaitRequest& w) {
        if (w.priority) heapPush(vipHeap,vipCount,w);
        else {
            WaitNode* node=new WaitNode{w,nullptr};
            if (ordinaryTail) ordinaryTail->next=node; else ordinaryHead=node;
            ordinaryTail=node; ++ordinaryCount;
        }
    }
    void swapState(Hotel& other) {
        // Chi doi quyen so huu, khong copy cac con tro thanh hai chu so huu.
        Booking* b=bookingHead; bookingHead=other.bookingHead; other.bookingHead=b;
        WaitNode* w=ordinaryHead; ordinaryHead=other.ordinaryHead; other.ordinaryHead=w;
        w=ordinaryTail; ordinaryTail=other.ordinaryTail; other.ordinaryTail=w;
        CancelNode* c=cancelTop; cancelTop=other.cancelTop; other.cancelTop=c;
        for (int f=0; f<FLOORS; ++f) for (int r=0; r<ROOMS_PER_FLOOR; ++r) {
            BookingNode* t=trees[f][r]; trees[f][r]=other.trees[f][r]; other.trees[f][r]=t;
        }
        for (int i=0; i<MAX_PENDING; ++i) {
            WaitRequest wr=vipHeap[i]; vipHeap[i]=other.vipHeap[i]; other.vipHeap[i]=wr;
            ServiceRequest sr=serviceHeap[i]; serviceHeap[i]=other.serviceHeap[i]; other.serviceHeap[i]=sr;
        }
        int* a[]={&vipCount,&ordinaryCount,&serviceCount,&bookingCount,&nextBooking,&nextWait,&nextService};
        int* d[]={&other.vipCount,&other.ordinaryCount,&other.serviceCount,&other.bookingCount,&other.nextBooking,&other.nextWait,&other.nextService};
        for (int i=0;i<7;++i) { int x=*a[i]; *a[i]=*d[i]; *d[i]=x; }
        long long seq=nextSequence; nextSequence=other.nextSequence; other.nextSequence=seq;
    }
};


#ifndef HOTEL_NO_MAIN
int main() {
 Hotel h;h.requestService(101,"cleaning","",1);h.requestService(102,"food","",5);
 std::puts(h.processService().message);
 return 0;
}
#endif
