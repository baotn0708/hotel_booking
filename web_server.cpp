// Máy chủ HTTP cục bộ dùng lớp Hotel từ main.cpp.
// HOTEL_NO_MAIN loại phần menu và hàm main của chương trình terminal.
#define HOTEL_NO_MAIN
#include "main.cpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <climits>
#include <ctime>
#include <csignal>
#include <sys/socket.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <strings.h>

namespace web {
volatile std::sig_atomic_t stopping = 0;
// Bộ đệm tự quản lý bằng new[]/delete[], không dùng string/vector/map.
class Buffer {
    char* bytes;
    size_t length, capacity;
public:
    Buffer() : bytes(new char[4096]), length(0), capacity(4096) { bytes[0] = 0; }
    ~Buffer() { delete[] bytes; }
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    void reserve(size_t need) {
        if (need <= capacity) return;
        while (capacity < need) capacity *= 2;
        char* next = new char[capacity];
        std::memcpy(next, bytes, length + 1);
        delete[] bytes;
        bytes = next;
    }
    void add(const char* text) {
        size_t n = std::strlen(text);
        reserve(length + n + 1);
        std::memcpy(bytes + length, text, n + 1);
        length += n;
    }
    void append(const char* text, size_t n) {
        reserve(length + n + 1);
        std::memcpy(bytes + length, text, n);
        length += n;
        bytes[length] = 0;
    }
    void print(const char* format, ...) {
        va_list args, copy;
        va_start(args, format);
        va_copy(copy, args);
        int n = std::vsnprintf(nullptr, 0, format, copy);
        va_end(copy);
        if (n >= 0) {
            reserve(length + static_cast<size_t>(n) + 1);
            std::vsnprintf(bytes + length, capacity - length, format, args);
            length += static_cast<size_t>(n);
        }
        va_end(args);
    }
    void json(const char* text) {
        add("\"");
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; ++p) {
            if (*p == '"' || *p == '\\') { char escaped[] = {'\\', static_cast<char>(*p), 0}; add(escaped); }
            else if (*p < 32) print("\\u%04x", static_cast<unsigned>(*p));
            else { char c[] = {static_cast<char>(*p), 0}; add(c); }
        }
        add("\"");
    }
    const char* data() const { return bytes; }
    size_t size() const { return length; }
};

struct Param { char key[40], value[1024]; };
struct Params {
    Param entries[32];
    int size = 0;
    const char* get(const char* key, const char* fallback = "") const {
        for (int i = 0; i < size; ++i) if (!std::strcmp(key, entries[i].key)) return entries[i].value;
        return fallback;
    }
};

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool decode(const char* input, size_t n, char* out, size_t cap) {
    size_t used = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        if (c == '%') {
            if (i + 2 >= n || hex(input[i + 1]) < 0 || hex(input[i + 2]) < 0) return false;
            c = static_cast<unsigned char>(hex(input[i + 1]) * 16 + hex(input[i + 2]));
            i += 2;
        } else if (c == '+') c = ' ';
        if (c < 32 || c == 127 || used + 1 >= cap) return false;
        out[used++] = static_cast<char>(c);
    }
    out[used] = 0;
    return true;
}

bool parseParams(const char* text, Params& out) {
    while (*text) {
        const char* end = std::strchr(text, '&');
        if (!end) end = text + std::strlen(text);
        const char* equals = static_cast<const char*>(std::memchr(text, '=', static_cast<size_t>(end - text)));
        if (!equals || out.size >= 32) return false;
        Param& entry = out.entries[out.size];
        if (!decode(text, static_cast<size_t>(equals - text), entry.key, sizeof(entry.key)) || !entry.key[0] ||
            !decode(equals + 1, static_cast<size_t>(end - equals - 1), entry.value, sizeof(entry.value))) return false;
        for (int i = 0; i < out.size; ++i) if (!std::strcmp(out.entries[i].key, entry.key)) return false;
        ++out.size;
        text = *end ? end + 1 : end;
    }
    return true;
}

bool number(const char* text, long long min, long long max, long long& value) {
    if (!text[0]) return false;
    for (const char* p = text; *p; ++p) if (*p < '0' || *p > '9') return false;
    errno = 0;
    char* end = nullptr;
    value = std::strtoll(text, &end, 10);
    return errno != ERANGE && !*end && value >= min && value <= max;
}

bool integer(const Params& p, const char* name, int min, int max, int& value, const char* fallback = "") {
    long long result = 0;
    if (!number(p.get(name, fallback), min, max, result)) return false;
    value = static_cast<int>(result);
    return true;
}

bool sendAll(int fd, const char* data, size_t length) {
    while (length) {
        ssize_t sent = ::send(fd, data, length, 0);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) return false;
        data += sent;
        length -= static_cast<size_t>(sent);
    }
    return true;
}

void response(int fd, int status, const char* mime, const char* body, size_t length) {
    const char* reason = status == 200 ? "OK" : status == 400 ? "Bad Request" : status == 403 ? "Forbidden" :
        status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" : status == 413 ? "Content Too Large" : "Internal Server Error";
    char head[1200];
    int n = std::snprintf(head, sizeof(head),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: same-origin\r\n"
        "Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'\r\n\r\n",
        status, reason, mime, length);
    if (n > 0 && static_cast<size_t>(n) < sizeof(head) && sendAll(fd, head, static_cast<size_t>(n))) sendAll(fd, body, length);
}

void jsonResponse(int fd, int status, const Buffer& json) { response(fd, status, "application/json; charset=utf-8", json.data(), json.size()); }
void error(int fd, int status, const char* message) {
    Buffer b;
    b.add("{\"ok\":false,\"message\":"); b.json(message); b.add("}");
    jsonResponse(fd, status, b);
}

void dateJson(Buffer& out, int date) { char text[11]; formatDate(date, text); out.json(text); }

bool interval(const Params& p, int& in, int& out, bool defaults = false) {
    char today[11] = "", tomorrow[11] = "";
    if (defaults) {
        std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_r(&now, &local);
        std::strftime(today, sizeof(today), "%Y-%m-%d", &local);
        int day = 0;
        if (!parseDate(today, day)) return false;
        formatDate(day + 1, tomorrow);
    }
    return parseDate(p.get("checkIn", today), in) && parseDate(p.get("checkOut", tomorrow), out) && in < out;
}

void state(int fd, Hotel& hotel, const Params& p) {
    int in = 0, out = 0, type = 0;
    long long min = 0, max = 0;
    const char* sort = p.get("sort", "asc");
    if (!interval(p, in, out, true) || !integer(p, "type", 0, 3, type, "0") ||
        !number(p.get("minPrice", "0"), 0, 1000000000LL, min) ||
        !number(p.get("maxPrice", "1000000000"), min, 1000000000LL, max) ||
        (std::strcmp(sort, "asc") && std::strcmp(sort, "desc"))) {
        error(fd, 400, "Bộ lọc không hợp lệ. Ngày trả phải sau ngày nhận; giá từ 0 đến 1 tỷ đồng."); return;
    }
    Room* sorted[FLOORS * ROOMS_PER_FLOOR];
    int count = hotel.queryRooms(in, out, type, min, max, !std::strcmp(sort, "desc"), sorted, FLOORS * ROOMS_PER_FLOOR);
    WaitRequest waits[MAX_PENDING];
    ServiceRequest services[MAX_PENDING];
    int waiting = hotel.copyWaits(waits, MAX_PENDING), pending = hotel.copyServices(services, MAX_PENDING);
    int free = 0, active = 0;
    Buffer b;
    b.add("{\"ok\":true,\"rooms\":[");
    for (int f = 0; f < FLOORS; ++f) for (int r = 0; r < ROOMS_PER_FLOOR; ++r) {
        const Room& room = hotel.rooms[f][r];
        bool available = hotel.available(room.id, in, out);
        bool matches = (!type || type == room.type) && room.price >= min && room.price <= max;
        if (available) ++free;
        if (f || r) b.add(",");
        b.print("{\"id\":%d,\"floor\":%d,\"type\":%d,\"typeName\":", room.id, room.floor, room.type);
        b.json(typeName(room.type));
        b.print(",\"price\":%lld,\"available\":%s,\"matches\":%s}", room.price, available ? "true" : "false", matches ? "true" : "false");
    }
    b.add("],\"roomOrder\":[");
    for (int i = 0; i < count; ++i) { if (i) b.add(","); b.print("%d", sorted[i]->id); }
    b.add("],\"bookings\":[");
    bool first = true;
    for (Booking* booking = hotel.bookingHead; booking; booking = booking->next) {
        if (!first) b.add(",");
        first = false;
        if (booking->active) ++active;
        b.print("{\"id\":%d,\"roomId\":%d,\"guest\":", booking->id, booking->roomId);
        b.json(booking->guest); b.add(",\"phone\":"); b.json(booking->phone);
        b.add(",\"checkIn\":"); dateJson(b, booking->checkIn); b.add(",\"checkOut\":"); dateJson(b, booking->checkOut);
        Room* room = hotel.findRoom(booking->roomId);
        b.print(",\"active\":%s,\"total\":%lld}", booking->active ? "true" : "false", room->price * (booking->checkOut - booking->checkIn));
    }
    b.add("],\"waitlist\":[");
    for (int i = 0; i < waiting; ++i) {
        const WaitRequest& w = waits[i];
        if (i) b.add(",");
        b.print("{\"id\":%d,\"guest\":", w.id); b.json(w.guest); b.add(",\"phone\":"); b.json(w.phone);
        b.add(",\"checkIn\":"); dateJson(b, w.checkIn); b.add(",\"checkOut\":"); dateJson(b, w.checkOut);
        b.print(",\"type\":%d,\"typeName\":", w.type); b.json(w.type ? typeName(w.type) : "Tất cả");
        b.print(",\"maxPrice\":%lld,\"priority\":%d,\"sequence\":%lld}", w.maxPrice, w.priority, w.sequence);
    }
    b.add("],\"services\":[");
    for (int i = 0; i < pending; ++i) {
        const ServiceRequest& s = services[i];
        if (i) b.add(",");
        b.print("{\"id\":%d,\"roomId\":%d,\"kind\":", s.id, s.roomId); b.json(s.kind);
        b.add(",\"note\":"); b.json(s.note);
        b.print(",\"urgency\":%d,\"sequence\":%lld}", s.urgency, s.sequence);
    }
    b.print("],\"undoBookingId\":%d,\"stats\":{\"totalRooms\":%d,\"availableRooms\":%d,\"activeBookings\":%d,\"waiting\":%d,\"pendingServices\":%d},\"query\":{\"checkIn\":",
        hotel.undoBookingId(), FLOORS * ROOMS_PER_FLOOR, free, active, waiting, pending);
    dateJson(b, in); b.add(",\"checkOut\":"); dateJson(b, out);
    b.print(",\"type\":%d,\"minPrice\":%lld,\"maxPrice\":%lld,\"sort\":", type, min, max);
    b.json(sort); b.add("}}");
    jsonResponse(fd, 200, b);
}

void mutate(int fd, Hotel& hotel, const char* path, const Params& p, const char* dataPath) {
    int id = 0, in = 0, out = 0, type = 0, priority = 0;
    long long price = 0;
    Result result{};
    bool valid = true;
    if (!std::strcmp(path, "/api/book")) {
        valid = integer(p, "roomId", 1, INT_MAX, id) && interval(p, in, out);
        if (valid) result = hotel.book(id, p.get("guest"), p.get("phone"), in, out);
    } else if (!std::strcmp(path, "/api/cancel")) {
        valid = integer(p, "bookingId", 1, INT_MAX, id);
        if (valid) result = hotel.cancel(id);
    } else if (!std::strcmp(path, "/api/undo")) result = hotel.undo();
    else if (!std::strcmp(path, "/api/wait")) {
        valid = interval(p, in, out) && integer(p, "type", 0, 3, type) &&
            number(p.get("maxPrice"), 0, 1000000000LL, price) && integer(p, "priority", 0, 5, priority);
        if (valid) result = hotel.enqueueWait(p.get("guest"), p.get("phone"), in, out, type, price, priority);
    } else if (!std::strcmp(path, "/api/wait/remove")) {
        valid = integer(p, "id", 1, INT_MAX, id);
        if (valid) result = hotel.removeWait(id);
    } else if (!std::strcmp(path, "/api/wait/process")) result = hotel.processWaitlist();
    else if (!std::strcmp(path, "/api/service")) {
        valid = integer(p, "roomId", 1, INT_MAX, id) && integer(p, "urgency", 1, 5, priority);
        if (valid) result = hotel.requestService(id, p.get("kind"), p.get("note"), priority);
    } else if (!std::strcmp(path, "/api/service/process")) result = hotel.processService();
    else { error(fd, 404, "Không tìm thấy chức năng."); return; }
    if (!valid) { error(fd, 400, "Thiếu tham số hoặc tham số không hợp lệ."); return; }
    if (result.ok) {
        Result saved = hotel.save(dataPath);
        if (!saved.ok) {
            // File trên đĩa là trạng thái đã xác nhận gần nhất: khôi phục nếu ghi thất bại.
            Result restored = hotel.load(dataPath);
            if (!restored.ok) stopping = 1;
            error(fd, 500, restored.ok ? "Không lưu được dữ liệu; thao tác đã được khôi phục về trước khi thay đổi." : "Lỗi lưu và khôi phục dữ liệu. Hãy dừng máy chủ và kiểm tra quyền ghi.");
            return;
        }
    }
    Buffer b;
    b.print("{\"ok\":%s,\"id\":%d,\"message\":", result.ok ? "true" : "false", result.id);
    b.json(result.message); b.add("}");
    jsonResponse(fd, result.ok ? 200 : 400, b);
}

// Snapshot quan sat: lien ket/cau truc heap lay truc tiep tu C++, khong dung lai tu danh sach da sap.
void inspectBooking(Buffer& b, const Booking* p, int next = -1) {
    b.print("{\"id\":%d,\"roomId\":%d,\"guest\":",p->id,p->roomId); b.json(p->guest);
    b.add(",\"phone\":"); b.json(p->phone); b.add(",\"checkIn\":"); dateJson(b,p->checkIn);
    b.add(",\"checkOut\":"); dateJson(b,p->checkOut);
    b.print(",\"start\":%d,\"end\":%d,\"active\":%s,\"next\":%d}",p->checkIn,p->checkOut,p->active?"true":"false",next>=0?next:(p->next?p->next->id:0));
}
void inspectWait(Buffer& b, const WaitRequest& w, int next = -1) {
    b.print("{\"id\":%d,\"guest\":",w.id); b.json(w.guest);
    b.print(",\"priority\":%d,\"sequence\":%lld,\"type\":%d,\"maxPrice\":%lld",w.priority,w.sequence,w.type,w.maxPrice);
    if(next>=0)b.print(",\"next\":%d",next);
    b.add("}");
}
void structures(int fd, Hotel& live, const Params& params) {
    const char* mode=params.get("demo","0");
    if (std::strcmp(mode,"0") && std::strcmp(mode,"1")) { error(fd,400,"demo phải là 0 hoặc 1."); return; }
    bool demo=!std::strcmp(mode,"1");
    Hotel sample;
    if (demo) {
        int base=0; parseDate("2030-06-01",base);
        const int offsets[]={16,8,24,4,12,20,28};
        for (int i=0;i<7;++i) sample.book(101,"Khách minh họa","0900000000",base+offsets[i],base+offsets[i]+2);
        for (int f=0;f<FLOORS;++f) for(int r=0;r<ROOMS_PER_FLOOR;++r)
            sample.book(sample.rooms[f][r].id,"Khách lưu trú mẫu","0900000001",base,base+2);
        sample.enqueueWait("An · đến trước","0900000002",base,base+2,0,MAX_PRICE,0);
        sample.enqueueWait("Bình · đến sau","0900000003",base,base+2,0,MAX_PRICE,0);
        const int priorities[]={2,5,3,5,1};
        for(int i=0;i<5;++i) { char name[40]; std::snprintf(name,sizeof(name),"VIP %d",i+1); sample.enqueueWait(name,"0900000004",base,base+2,0,MAX_PRICE,priorities[i]); }
        int a=sample.book(102,"Lượt hủy trước","0900000005",base+8,base+10).id;
        int c=sample.book(103,"Lượt hủy sau","0900000006",base+12,base+14).id;
        sample.cancel(a); sample.cancel(c);
        for(int i=0;i<5;++i) sample.requestService(101+i,i%2?"food":"cleaning","Yêu cầu minh họa",priorities[i]);
    }
    Hotel& h=demo?sample:live;
    Buffer b; b.print("{\"ok\":true,\"demo\":%s,\"rooms\":[",demo?"true":"false");
    for(int f=0;f<FLOORS;++f) for(int r=0;r<ROOMS_PER_FLOOR;++r) {
        const Room& room=h.rooms[f][r]; if(f||r)b.add(",");
        b.print("{\"id\":%d,\"floor\":%d,\"row\":%d,\"col\":%d,\"type\":%d,\"price\":%lld}",room.id,room.floor,f,r,room.type,room.price);
    }
    b.add("],\"trees\":[");
    for(int f=0;f<FLOORS;++f) for(int r=0;r<ROOMS_PER_FLOOR;++r) {
        int id=h.rooms[f][r].id; const BookingNode* root=h.inspectTree(id);
        if(f||r)b.add(","); b.print("{\"roomId\":%d,\"root\":%d,\"nodes\":[",id,root?root->booking->id:0);
        // Duyet bang mang stack de xuat cay sau, khong de quy theo chieu cao.
        const BookingNode* pending[MAX_BOOKINGS]; int n=0; bool first=true; if(root)pending[n++]=root;
        while(n) {
            const BookingNode* p=pending[--n]; if(!first)b.add(","); first=false;
            b.print("{\"id\":%d,\"left\":%d,\"right\":%d,\"maxOut\":%d,\"start\":%d,\"end\":%d,\"checkIn\":",p->booking->id,p->left?p->left->booking->id:0,p->right?p->right->booking->id:0,p->maxOut,p->booking->checkIn,p->booking->checkOut);
            dateJson(b,p->booking->checkIn); b.add(",\"checkOut\":");dateJson(b,p->booking->checkOut);b.add("}");
            if(p->right)pending[n++]=p->right; if(p->left)pending[n++]=p->left;
        }
        b.add("]}");
    }
    b.add("],\"history\":["); bool first=true;
    for(const Booking* p=h.bookingHead;p;p=p->next) {if(!first)b.add(",");first=false;inspectBooking(b,p);}
    b.add("],\"queue\":[");first=true;
    for(const WaitNode* p=h.inspectQueue();p;p=p->next) {if(!first)b.add(",");first=false;inspectWait(b,p->value,p->next?p->next->value.id:0);}
    b.add("],\"stack\":[");first=true;
    for(const CancelNode* p=h.inspectStack();p;p=p->next) {if(!first)b.add(",");first=false;inspectBooking(b,p->booking,p->next?p->next->booking->id:0);}
    b.add("],\"vip\":[");int count=0;const WaitRequest* vip=h.inspectVIP(count);
    for(int i=0;i<count;++i){if(i)b.add(",");inspectWait(b,vip[i]);}
    b.add("],\"services\":[");const ServiceRequest* services=h.inspectServices(count);
    for(int i=0;i<count;++i) {
        const ServiceRequest& s=services[i];if(i)b.add(",");
        b.print("{\"id\":%d,\"roomId\":%d,\"priority\":%d,\"sequence\":%lld,\"kind\":",s.id,s.roomId,s.urgency,s.sequence);
        b.json(s.kind);b.add(",\"note\":");b.json(s.note);b.add("}");
    }
    b.add("]}");jsonResponse(fd,200,b);
}

void staticFile(int fd, const char* path, const char* root) {
    const char* file = nullptr;
    const char* mime = nullptr;
    if (!std::strcmp(path, "/") || !std::strcmp(path, "/index.html")) { file = "index.html"; mime = "text/html; charset=utf-8"; }
    else if (!std::strcmp(path, "/styles.css")) { file = "styles.css"; mime = "text/css; charset=utf-8"; }
    else if (!std::strcmp(path, "/structures.js")) { file = "structures.js"; mime = "text/javascript; charset=utf-8"; }
    else if (!std::strcmp(path, "/structures.css")) { file = "structures.css"; mime = "text/css; charset=utf-8"; }
    else if (!std::strcmp(path, "/app.js")) { file = "app.js"; mime = "text/javascript; charset=utf-8"; }
    else { error(fd, 404, "Không tìm thấy trang."); return; }
    char full[4096];
    int n = std::snprintf(full, sizeof(full), "%s/%s", root, file);
    if (n < 0 || static_cast<size_t>(n) >= sizeof(full)) { error(fd, 500, "Đường dẫn quá dài."); return; }
    FILE* f = std::fopen(full, "rb");
    if (!f) { error(fd, 404, "Không đọc được giao diện. Chạy từ thư mục hotel_booking hoặc đặt --web-root."); return; }
    Buffer b;
    char chunk[8192];
    size_t read = 0;
    while ((read = std::fread(chunk, 1, sizeof(chunk), f))) b.append(chunk, read);
    bool failed = std::ferror(f);
    std::fclose(f);
    if (failed) error(fd, 500, "Không đọc được tệp giao diện.");
    else response(fd, 200, mime, b.data(), b.size());
}

void handle(int fd, Hotel& hotel, const char* dataPath, const char* root, int port) {
    char request[24577]; // 16 KiB header + 8 KiB body + byte NUL.
    size_t used = 0;
    char* end = nullptr;
    request[0] = 0;
    while (!(end = std::strstr(request, "\r\n\r\n"))) {
        if (used >= 16384) { error(fd, 413, "Header quá lớn."); return; }
        ssize_t got = ::recv(fd, request + used, sizeof(request) - used - 1, 0);
        if (got <= 0) return;
        if (std::memchr(request + used, 0, static_cast<size_t>(got))) { error(fd, 400, "Yêu cầu chứa byte không hợp lệ."); return; }
        used += static_cast<size_t>(got);
        request[used] = 0;
    }
    size_t headerLength = static_cast<size_t>(end + 4 - request);
    if (headerLength > 16384) { error(fd, 413, "Header quá lớn."); return; }
    char* lineEnd = std::strstr(request, "\r\n");
    if (!lineEnd) { error(fd, 400, "HTTP không hợp lệ."); return; }
    *lineEnd = 0;
    char method[10], target[2048], version[16], extra;
    if (std::sscanf(request, "%9s %2047s %15s %c", method, target, version, &extra) != 3 ||
        std::strcmp(version, "HTTP/1.1") || target[0] != '/') { error(fd, 400, "HTTP không hợp lệ."); return; }
    long long contentLength = 0;
    bool sawLength = false, sawHost = false, forbidden = false;
    char expectedHost[64], alternateHost[64], expectedOrigin[80], alternateOrigin[80];
    std::snprintf(expectedHost, sizeof(expectedHost), "127.0.0.1:%d", port);
    std::snprintf(alternateHost, sizeof(alternateHost), "localhost:%d", port);
    std::snprintf(expectedOrigin, sizeof(expectedOrigin), "http://%s", expectedHost);
    std::snprintf(alternateOrigin, sizeof(alternateOrigin), "http://%s", alternateHost);
    bool form = false;
    for (char* line = lineEnd + 2; line < end;) {
        char* next = std::strstr(line, "\r\n");
        if (!next) { error(fd, 400, "Header không hợp lệ."); return; }
        *next = 0;
        char* colon = std::strchr(line, ':');
        if (!colon) { error(fd, 400, "Header không hợp lệ."); return; }
        *colon = 0;
        char* value = colon + 1;
        while (*value == ' ' || *value == '\t') ++value;
        char* tail = value + std::strlen(value);
        while (tail > value && (tail[-1] == ' ' || tail[-1] == '\t')) *--tail = 0;
        if (!strcasecmp(line, "Content-Length")) {
            if (sawLength || !number(value, 0, 8192, contentLength)) { error(fd, 413, "Content-Length không hợp lệ hoặc nội dung quá lớn."); return; }
            sawLength = true;
        } else if (!strcasecmp(line, "Transfer-Encoding")) { error(fd, 400, "Không hỗ trợ Transfer-Encoding."); return; }
        else if (!strcasecmp(line, "Host")) {
            if (sawHost || (std::strcmp(value, expectedHost) && std::strcmp(value, alternateHost))) forbidden = true;
            sawHost = true;
        } else if (!strcasecmp(line, "Origin")) {
            if (!std::strcmp(method, "POST") && std::strcmp(value, expectedOrigin) && std::strcmp(value, alternateOrigin)) forbidden = true;
        } else if (!std::strcmp(method, "POST") && !strcasecmp(line, "Sec-Fetch-Site") && !std::strcmp(value, "cross-site")) forbidden = true;
        else if (!strcasecmp(line, "Content-Type")) {
            const char* expected = "application/x-www-form-urlencoded";
            size_t n = std::strlen(expected);
            form = !strncasecmp(value, expected, n) && (!value[n] || value[n] == ';');
        }
        line = next + 2;
    }
    if (!sawHost || forbidden) { error(fd, 403, "Máy chủ chỉ nhận yêu cầu từ giao diện cục bộ cùng nguồn."); return; }
    size_t total = headerLength + static_cast<size_t>(contentLength);
    while (used < total) {
        ssize_t got = ::recv(fd, request + used, total - used, 0);
        if (got <= 0) { error(fd, 400, "Nội dung yêu cầu chưa đầy đủ."); return; }
        if (std::memchr(request + used, 0, static_cast<size_t>(got))) { error(fd, 400, "Nội dung không hợp lệ."); return; }
        used += static_cast<size_t>(got);
    }
    request[total] = 0;
    Params params;
    char* query = std::strchr(target, '?');
    if (query) { *query++ = 0; }
    if (!std::strcmp(method, "GET")) {
        if (query && !parseParams(query, params)) { error(fd, 400, "Query không hợp lệ."); return; }
        if (!std::strcmp(target, "/api/state")) state(fd, hotel, params);
        else if (!std::strcmp(target, "/api/structures")) structures(fd, hotel, params);
        else if (!std::strcmp(target, "/api/health")) { Buffer b; b.add("{\"ok\":true,\"backend\":\"C++\"}"); jsonResponse(fd, 200, b); }
        else staticFile(fd, target, root);
    } else if (!std::strcmp(method, "POST")) {
        if (query || (contentLength && !form) || !parseParams(request + headerLength, params)) {
            error(fd, 400, "Gửi dữ liệu dạng application/x-www-form-urlencoded, không trùng tên tham số."); return;
        }
        mutate(fd, hotel, target, params, dataPath);
    } else error(fd, 405, "Chỉ hỗ trợ GET và POST.");
}

void stop(int) { stopping = 1; }
} // namespace web

int main(int argc, char** argv) {
    int port = 8080;
    const char* dataPath = "web_data.bin";
    const char* root = "web";
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--help")) {
            std::puts("Cach dung: ./build/hotel_web [--port 8080] [--data web_data.bin] [--web-root web]"); return 0;
        }
        if (i + 1 >= argc) { std::fprintf(stderr, "Thieu gia tri cho %s\n", argv[i]); return 1; }
        if (!std::strcmp(argv[i], "--port")) {
            long long n = 0;
            if (!web::number(argv[++i], 1024, 65535, n)) { std::fputs("Cong phai tu 1024 den 65535.\n", stderr); return 1; }
            port = static_cast<int>(n);
        } else if (!std::strcmp(argv[i], "--data")) dataPath = argv[++i];
        else if (!std::strcmp(argv[i], "--web-root")) root = argv[++i];
        else { std::fprintf(stderr, "Tuy chon khong hop le: %s\n", argv[i]); return 1; }
    }
    char lockPath[4096];
    int length = std::snprintf(lockPath, sizeof(lockPath), "%s.lock", dataPath);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(lockPath)) return 1;
    int lock = ::open(lockPath, O_CREAT | O_RDWR, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) < 0) {
        std::fputs("Khong khoa duoc tep du lieu (co the mot may chu khac dang su dung).\n", stderr);
        if (lock >= 0) ::close(lock);
        return 1;
    }
    Hotel hotel;
    FILE* existing = std::fopen(dataPath, "rb");
    bool exists = existing != nullptr;
    int openError = errno;
    if (existing) std::fclose(existing);
    if (!exists && openError != ENOENT) { std::perror("Khong doc duoc du lieu"); ::close(lock); return 1; }
    Result loaded = exists ? hotel.load(dataPath) : hotel.save(dataPath);
    if (!loaded.ok) { std::fprintf(stderr, "%s\n", loaded.message); ::close(lock); return 1; }
    int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) { std::perror("socket"); ::close(lock); return 1; }
    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0 || ::listen(listener, 16) < 0) {
        std::perror("Khong mo duoc cong web"); ::close(listener); ::close(lock); return 1;
    }
    std::signal(SIGPIPE, SIG_IGN);
    struct sigaction action{};
    action.sa_handler = web::stop;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
    std::printf("An Nhien Hotel: http://127.0.0.1:%d\nDu lieu: %s\nNhan Ctrl+C de dung.\n", port, dataPath);
    std::fflush(stdout);
    while (!web::stopping) {
        int client = ::accept(listener, nullptr, nullptr);
        if (client < 0) { if (errno == EINTR) continue; std::perror("accept"); break; }
        timeval timeout{5, 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        web::handle(client, hotel, dataPath, root, port);
        ::close(client);
    }
    ::close(listener);
    flock(lock, LOCK_UN);
    ::close(lock);
    return 0;
}
