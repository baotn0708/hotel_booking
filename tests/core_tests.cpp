// Kiểm thử trực tiếp nghiệp vụ C++; không cần web hoặc thư viện kiểm thử ngoài.
#define HOTEL_NO_MAIN
#include "../main.cpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <unistd.h>

static int day(const char* text) {
    int result = 0;
    assert(parseDate(text, result));
    return result;
}

static int bookingCount(const Hotel& hotel) {
    int result = 0;
    for (Booking* p = hotel.bookingHead; p; p = p->next) ++result;
    return result;
}

static Booking* guestBooking(Hotel& hotel, const char* guest) {
    for (Booking* p = hotel.bookingHead; p; p = p->next)
        if (std::strcmp(p->guest, guest) == 0 && p->active) return p;
    return nullptr;
}

static void fillRooms(Hotel& hotel, int in, int out, int* bookingIds) {
    int k = 0;
    for (int f = 0; f < FLOORS; ++f) {
        for (int r = 0; r < ROOMS_PER_FLOOR; ++r) {
            char name[40];
            std::snprintf(name, sizeof(name), "Guest %d", k);
            Result added = hotel.book(hotel.rooms[f][r].id, name, "0901234567", in, out);
            assert(added.ok);
            bookingIds[k++] = added.id;
        }
    }
}

static void testDates() {
    int n = 0;
    assert(parseDate("2000-02-29", n));
    assert(parseDate("2024-02-29", n));
    assert(!parseDate("2023-02-29", n));
    assert(!parseDate("2100-02-29", n));
    assert(!parseDate("2026-04-31", n));
    assert(!parseDate("2026-00-01", n));
    assert(!parseDate("2026-13-01", n));
    assert(!parseDate("2026-01-00", n));
    assert(!parseDate("2026-1-01", n));
    assert(!parseDate("2026-01-01extra", n));
    assert(!parseDate("xxxx-xx-xx", n));
    assert(!parseDate("1999-12-31", n));
    assert(!parseDate("2101-01-01", n));
    assert(day("2024-03-01") - day("2024-02-28") == 2);
    assert(day("2023-03-01") - day("2023-02-28") == 1);
    assert(day("2001-01-01") - day("2000-01-01") == 366);
    const char* dates[] = {"2000-01-01", "2000-02-29", "2026-11-14", "2100-12-31"};
    for (int i = 0; i < 4; ++i) {
        char text[11];
        formatDate(day(dates[i]), text);
        assert(std::strcmp(text, dates[i]) == 0);
    }
}

static void testIntervalsAndHistory() {
    Hotel hotel;
    const int room = hotel.rooms[0][0].id;
    const int room2 = hotel.rooms[0][1].id;
    int in = day("2026-11-14"), out = day("2026-11-17");
    Result first = hotel.book(room, "Nguyen An", "0901234567", in, out);
    assert(first.ok);
    assert(!hotel.available(room, in, out));
    assert(!hotel.available(room, in + 1, out + 2));
    assert(!hotel.available(room, in - 1, out - 1));
    assert(!hotel.available(room, in - 1, out + 1));
    assert(!hotel.available(room, in + 1, out - 1));
    assert(hotel.available(room, in - 2, in));
    assert(hotel.available(room, out, out + 2));
    assert(hotel.available(room2, in, out));
    assert(hotel.book(room2, "Same check-in", "0901234567", in, out).ok);
    assert(hotel.book(room, "Next guest", "0901234567", out, out + 2).ok);
    assert(hotel.book(room, "Prior guest", "0901234567", in - 2, in).ok);
    int before = bookingCount(hotel);
    assert(!hotel.book(room, "Overlap", "0901234567", in, out).ok);
    assert(bookingCount(hotel) == before);
    assert(hotel.cancel(first.id).ok);
    assert(hotel.available(room, in, out));
    assert(hotel.findBooking(first.id) && !hotel.findBooking(first.id)->active);
    assert(bookingCount(hotel) == before); // Lịch sử vẫn giữ đơn đã hủy.
    assert(!hotel.cancel(first.id).ok);
    assert(hotel.undo().ok);
    assert(hotel.findBooking(first.id)->active);
    assert(!hotel.available(room, in, out));
}

static void testUndoConflictAndLifo() {
    Hotel hotel;
    int in = day("2026-11-14"), out = in + 3;
    int room = hotel.rooms[0][0].id, room2 = hotel.rooms[0][1].id;
    Result a = hotel.book(room, "A", "0901234567", in, out);
    Result b = hotel.book(room2, "B", "0901234567", in, out);
    assert(a.ok && b.ok);
    assert(hotel.cancel(a.id).ok);
    assert(hotel.cancel(b.id).ok);
    assert(hotel.undoBookingId() == b.id);
    assert(hotel.undo().ok && hotel.findBooking(b.id)->active);
    assert(hotel.undoBookingId() == a.id);
    Result replacement = hotel.book(room, "Replacement", "0901234567", in, out);
    assert(replacement.ok);
    assert(!hotel.undo().ok);
    assert(hotel.undoBookingId() == a.id); // Thất bại không làm mất đỉnh stack.
    assert(!hotel.findBooking(a.id)->active);
    assert(hotel.cancel(replacement.id).ok);
    assert(hotel.undoBookingId() == replacement.id);
    assert(hotel.undo().ok);
    assert(hotel.undoBookingId() == a.id);
    assert(!hotel.undo().ok);
    assert(!hotel.cancel(-1).ok);
    assert(hotel.undoBookingId() == a.id);
    Hotel empty;
    assert(!empty.undo().ok && empty.undoBookingId() == 0);
}

static void testBstAgainstArrayModel() {
    Hotel hotel;
    const int base = day("2026-11-01");
    int ids[40], roomIds[40], starts[40], ends[40];
    bool active[40];
    // Đổi thứ tự chèn để BST phải tìm cả hai nhánh; hai phòng có khóa ngày trùng nhau.
    for (int i = 0; i < 40; ++i) {
        int slot = (i * 7) % 20;
        roomIds[i] = hotel.rooms[0][i / 20].id;
        starts[i] = base + slot * 4;
        ends[i] = starts[i] + 2;
        Result r = hotel.book(roomIds[i], "BST model", "0901234567", starts[i], ends[i]);
        assert(r.ok);
        ids[i] = r.id;
        active[i] = true;
    }
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) {
            for (int i = 0; i < 40; i += 3) {
                assert(hotel.cancel(ids[i]).ok);
                active[i] = false;
            }
        }
        for (int room = 0; room < 2; ++room) {
            for (int offset = -2; offset <= 82; ++offset) {
                for (int nights = 1; nights <= 5; ++nights) {
                    int in = base + offset, out = in + nights;
                    bool expected = true;
                    for (int i = 0; i < 40; ++i) {
                        if (active[i] && roomIds[i] == hotel.rooms[0][room].id &&
                            in < ends[i] && starts[i] < out) expected = false;
                    }
                    assert(hotel.available(hotel.rooms[0][room].id, in, out) == expected);
                }
            }
        }
    }
}

static void testSortAndBinarySearch() {
    Hotel hotel;
    Room* found[FLOORS * ROOMS_PER_FLOOR];
    const int in = day("2026-11-14"), out = in + 1;
    const int total = FLOORS * ROOMS_PER_FLOOR;
    int count = hotel.queryRooms(in, out, 0, 0, 1000000000LL, false, found, total);
    assert(count == total);
    for (int i = 1; i < count; ++i) assert(found[i - 1]->price <= found[i]->price);
    count = hotel.queryRooms(in, out, 0, 0, 1000000000LL, true, found, total);
    assert(count == total);
    for (int i = 1; i < count; ++i) assert(found[i - 1]->price >= found[i]->price);
    for (int type = 1; type <= 3; ++type) {
        int expected = 0;
        for (int f = 0; f < FLOORS; ++f)
            for (int r = 0; r < ROOMS_PER_FLOOR; ++r)
                if (hotel.rooms[f][r].type == type) ++expected;
        count = hotel.queryRooms(in, out, type, 0, 1000000000LL, false, found, total);
        assert(count == expected && count > 0);
        for (int i = 0; i < count; ++i) assert(found[i]->type == type);
    }
    long long exactPrice = hotel.rooms[0][0].price;
    int expected = 0;
    for (int f = 0; f < FLOORS; ++f)
        for (int r = 0; r < ROOMS_PER_FLOOR; ++r)
            if (hotel.rooms[f][r].price == exactPrice) ++expected;
    count = hotel.queryRooms(in, out, 0, exactPrice, exactPrice, false, found, total);
    assert(count == expected);
    for (int i = 0; i < count; ++i) assert(found[i]->price == exactPrice);
    assert(hotel.book(hotel.rooms[0][0].id, "Busy room", "0901234567", in, out).ok);
    count = hotel.queryRooms(in, out, 0, exactPrice, exactPrice, false, found, total);
    assert(count == expected - 1);
    assert(hotel.queryRooms(in, out, 0, 0, 1000000000LL, false, found, 2) == 2);
    assert(hotel.queryRooms(in, out, 0, 0, 1, false, found, total) == 0);
}

static void testWaitPriorityAndPromotion() {
    Hotel hotel;
    int in = day("2026-11-14"), out = in + 2;
    assert(!hotel.enqueueWait("Early wait", "0901234567", in, out, 0, 1000000000LL, 0).ok);
    int bookingIds[FLOORS * ROOMS_PER_FLOOR];
    fillRooms(hotel, in, out, bookingIds);
    Result ordinary1 = hotel.enqueueWait("Normal A", "0901234567", in, out, 0, 1000000000LL, 0);
    Result vipLow = hotel.enqueueWait("VIP low", "0901234567", in, out, 0, 1000000000LL, 1);
    Result vip1 = hotel.enqueueWait("VIP first", "0901234567", in, out, 0, 1000000000LL, 5);
    Result vip2 = hotel.enqueueWait("VIP second", "0901234567", in, out, 0, 1000000000LL, 5);
    Result ordinary2 = hotel.enqueueWait("Normal B", "0901234567", in, out, 0, 1000000000LL, 0);
    assert(ordinary1.ok && vipLow.ok && vip1.ok && vip2.ok && ordinary2.ok);
    WaitRequest waiting[512];
    assert(hotel.copyWaits(waiting, 512) == 5);
    assert(waiting[0].id == vip1.id && waiting[1].id == vip2.id);
    assert(waiting[2].id == vipLow.id && waiting[3].id == ordinary1.id && waiting[4].id == ordinary2.id);
    assert(hotel.cancel(bookingIds[0]).ok && hotel.cancel(bookingIds[1]).ok);
    assert(hotel.copyWaits(waiting, 512) == 5); // Hủy không tự ý lấy khách chờ.
    assert(hotel.processWaitlist().ok);
    assert(guestBooking(hotel, "VIP first") && guestBooking(hotel, "VIP second"));
    assert(guestBooking(hotel, "VIP first")->id < guestBooking(hotel, "VIP second")->id);
    assert(!guestBooking(hotel, "Normal A"));
    assert(hotel.copyWaits(waiting, 512) == 3);
    assert(waiting[0].id == vipLow.id && waiting[1].id == ordinary1.id && waiting[2].id == ordinary2.id);
    assert(hotel.removeWait(vipLow.id).ok);
    assert(!hotel.removeWait(vipLow.id).ok);
    assert(hotel.cancel(bookingIds[2]).ok && hotel.cancel(bookingIds[3]).ok);
    assert(hotel.processWaitlist().ok);
    assert(guestBooking(hotel, "Normal A") && guestBooking(hotel, "Normal B"));
    assert(guestBooking(hotel, "Normal A")->id < guestBooking(hotel, "Normal B")->id);
    assert(hotel.copyWaits(waiting, 512) == 0);
}

static void testWaitSkipsUnfulfillable() {
    Hotel hotel;
    int in = day("2026-11-14"), out = in + 2;
    int ids[FLOORS * ROOMS_PER_FLOOR];
    fillRooms(hotel, in, out, ids);
    Result suiteVip = hotel.enqueueWait("Suite VIP", "0901234567", in, out, 3, 1000000000LL, 5);
    Result normal = hotel.enqueueWait("Standard guest", "0901234567", in, out, 1, 1000000000LL, 0);
    assert(suiteVip.ok && normal.ok);
    int k = 0, standardId = 0;
    for (int f = 0; f < FLOORS; ++f)
        for (int r = 0; r < ROOMS_PER_FLOOR; ++r, ++k)
            if (!standardId && hotel.rooms[f][r].type == 1) standardId = ids[k];
    assert(standardId && hotel.cancel(standardId).ok);
    assert(hotel.processWaitlist().ok);
    assert(guestBooking(hotel, "Standard guest"));
    assert(!guestBooking(hotel, "Suite VIP"));
    WaitRequest waiting[2];
    assert(hotel.copyWaits(waiting, 2) == 1 && waiting[0].id == suiteVip.id);
}

static void testServicePriority() {
    Hotel hotel;
    const int room = hotel.rooms[0][0].id;
    Result low = hotel.requestService(room, "cleaning", "Clean towels", 1);
    Result high1 = hotel.requestService(room, "food", "Dinner", 5);
    Result middle = hotel.requestService(room, "other", "Repair lamp", 3);
    Result high2 = hotel.requestService(room, "cleaning", "Urgent cleaning", 5);
    assert(low.ok && high1.ok && middle.ok && high2.ok);
    ServiceRequest requests[512];
    assert(hotel.copyServices(requests, 512) == 4);
    assert(requests[0].id == high1.id && requests[1].id == high2.id);
    assert(requests[2].id == middle.id && requests[3].id == low.id);
    Result handled = hotel.processService();
    assert(handled.ok && handled.id == high1.id);
    assert(hotel.processService().id == high2.id);
    assert(hotel.processService().id == middle.id);
    assert(hotel.processService().id == low.id);
    assert(!hotel.processService().ok);
}

static void testValidationAndCapacity() {
    Hotel hotel;
    int in = day("2026-11-14"), out = in + 2;
    int room = hotel.rooms[0][0].id;
    assert(!hotel.book(-1, "A", "0901234567", in, out).ok);
    assert(!hotel.book(room, "", "0901234567", in, out).ok);
    assert(!hotel.book(room, "A", "", in, out).ok);
    assert(!hotel.book(room, "A", "not-a-phone", in, out).ok);
    assert(!hotel.book(room, "A", "0901234567", out, in).ok);
    assert(!hotel.book(room, "A", "0901234567", in, in).ok);
    char tooLong[200];
    for (int i = 0; i < 199; ++i) tooLong[i] = 'x';
    tooLong[199] = '\0';
    assert(!hotel.book(room, tooLong, "0901234567", in, out).ok);
    assert(bookingCount(hotel) == 0);
    const char* invalidUtf8[] = {
        "\xff", "\x80", "\xc0\xaf", "\xc2", "\xe0\x80\xaf", "\xe2\x28\xa1",
        "\xed\xa0\x80", "\xf0\x80\x80\xaf", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80"
    };
    for (int i = 0; i < 10; ++i) {
        assert(!hotel.book(room, invalidUtf8[i], "0901234567", in, out).ok);
        assert(!hotel.requestService(room, "food", invalidUtf8[i], 1).ok);
    }
    assert(hotel.book(room, "Nguyễn Ánh 😊", "0901234567", out, out + 1).ok);
    assert(hotel.requestService(room, "food", "Bữa sáng 🍜", 1).ok);
    assert(hotel.processService().ok);
    assert(!hotel.requestService(-1, "cleaning", "Test", 1).ok);
    assert(!hotel.requestService(room, "invalid", "Test", 1).ok);
    assert(!hotel.requestService(room, "food", "Test", 0).ok);
    assert(!hotel.requestService(room, "food", "Test", 6).ok);
    assert(!hotel.requestService(room, "food", tooLong, 1).ok);
    ServiceRequest services[512];
    assert(hotel.copyServices(services, 512) == 0);
    for (int i = 0; i < 512; ++i)
        assert(hotel.requestService(room, "cleaning", "Capacity", i % 5 + 1).ok);
    assert(!hotel.requestService(room, "cleaning", "Full", 1).ok);
    assert(hotel.copyServices(services, 512) == 512);
    assert(hotel.processService().ok);
    assert(hotel.requestService(room, "cleaning", "One free slot", 1).ok);

    int ids[FLOORS * ROOMS_PER_FLOOR];
    fillRooms(hotel, in, out, ids);
    assert(!hotel.enqueueWait("A", "0901234567", in, out, 4, 1000000000LL, 0).ok);
    assert(!hotel.enqueueWait("A", "0901234567", in, out, 0, -1, 0).ok);
    assert(!hotel.enqueueWait("A", "0901234567", in, out, 0, 1000000000LL, 6).ok);
    assert(!hotel.enqueueWait("A", "0901234567", in, out, 0, 1000000000LL, -1).ok);
    int removeId = 0;
    for (int i = 0; i < 512; ++i) {
        Result added = hotel.enqueueWait("Capacity", "0901234567", in, out, 0, 1000000000LL, i % 6);
        assert(added.ok);
        if (i == 123) removeId = added.id;
    }
    assert(!hotel.enqueueWait("Full", "0901234567", in, out, 0, 1000000000LL, 0).ok);
    WaitRequest waiting[512];
    assert(hotel.copyWaits(waiting, 512) == 512);
    assert(hotel.removeWait(removeId).ok);
    assert(hotel.enqueueWait("One free slot", "0901234567", in, out, 0, 1000000000LL, 0).ok);
}

static void assertSameState(Hotel& a, Hotel& b) {
    assert(bookingCount(a) == bookingCount(b));
    assert(a.undoBookingId() == b.undoBookingId());
    for (Booking* p = a.bookingHead; p; p = p->next) {
        Booking* q = b.findBooking(p->id);
        assert(q && p->roomId == q->roomId && p->active == q->active);
        assert(p->checkIn == q->checkIn && p->checkOut == q->checkOut);
        assert(std::strcmp(p->guest, q->guest) == 0 && std::strcmp(p->phone, q->phone) == 0);
    }
    WaitRequest wa[512], wb[512];
    int nw = a.copyWaits(wa, 512);
    assert(nw == b.copyWaits(wb, 512));
    for (int i = 0; i < nw; ++i) {
        assert(wa[i].id == wb[i].id && wa[i].type == wb[i].type);
        assert(wa[i].checkIn == wb[i].checkIn && wa[i].checkOut == wb[i].checkOut);
        assert(wa[i].priority == wb[i].priority && wa[i].sequence == wb[i].sequence);
        assert(wa[i].maxPrice == wb[i].maxPrice);
        assert(std::strcmp(wa[i].guest, wb[i].guest) == 0 && std::strcmp(wa[i].phone, wb[i].phone) == 0);
    }
    ServiceRequest sa[512], sb[512];
    int ns = a.copyServices(sa, 512);
    assert(ns == b.copyServices(sb, 512));
    for (int i = 0; i < ns; ++i) {
        assert(sa[i].id == sb[i].id && sa[i].roomId == sb[i].roomId);
        assert(sa[i].urgency == sb[i].urgency && sa[i].sequence == sb[i].sequence);
        assert(std::strcmp(sa[i].kind, sb[i].kind) == 0 && std::strcmp(sa[i].note, sb[i].note) == 0);
    }
}

static void testPersistence() {
    Hotel original;
    int in = day("2026-11-14"), out = in + 2;
    int ids[FLOORS * ROOMS_PER_FLOOR];
    fillRooms(original, in, out, ids);
    assert(original.enqueueWait("Normal", "0901234567", in, out, 0, 1000000000LL, 0).ok);
    assert(original.enqueueWait("VIP", "+84 901-234-567", in, out, 3, 1000000000LL, 5).ok);
    assert(original.requestService(original.rooms[0][0].id, "food", "Note with spaces", 3).ok);
    assert(original.requestService(original.rooms[0][1].id, "cleaning", "Towels", 5).ok);
    assert(original.cancel(ids[0]).ok && original.cancel(ids[1]).ok);
    char path[160], badPath[160], truncatedPath[160];
    std::snprintf(path, sizeof(path), "/tmp/hotel-core-tests-%ld.bin", static_cast<long>(getpid()));
    std::snprintf(badPath, sizeof(badPath), "/tmp/hotel-core-tests-%ld-bad.bin", static_cast<long>(getpid()));
    std::snprintf(truncatedPath, sizeof(truncatedPath), "/tmp/hotel-core-tests-%ld-truncated.bin", static_cast<long>(getpid()));
    assert(original.save(path).ok);
    Hotel loaded;
    assert(loaded.load(path).ok);
    assertSameState(original, loaded);

    FILE* bad = std::fopen(badPath, "wb");
    assert(bad);
    std::fputs("This is not a hotel snapshot.\n", bad);
    std::fclose(bad);
    assert(!loaded.load(badPath).ok);
    assertSameState(original, loaded); // File lỗi không được phá trạng thái đang chạy.
    FILE* input = std::fopen(path, "rb");
    FILE* output = std::fopen(truncatedPath, "wb");
    assert(input && output);
    std::fseek(input, 0, SEEK_END);
    long size = std::ftell(input);
    std::rewind(input);
    for (long i = 0; i < size / 2; ++i) std::fputc(std::fgetc(input), output);
    std::fclose(input);
    std::fclose(output);
    assert(!loaded.load(truncatedPath).ok);
    assertSameState(original, loaded);
    assert(loaded.undo().ok && loaded.findBooking(ids[1])->active);
    assert(loaded.undoBookingId() == ids[0]);
    assert(loaded.undo().ok && loaded.findBooking(ids[0])->active);
    assert(loaded.undoBookingId() == 0);
    Result newBooking = loaded.book(loaded.rooms[0][0].id, "After reload", "0901234567", out, out + 1);
    assert(newBooking.ok && newBooking.id > FLOORS * ROOMS_PER_FLOOR);
    std::remove(path);
    std::remove(badPath);
    std::remove(truncatedPath);
}

int main() {
    testDates();
    testIntervalsAndHistory();
    testUndoConflictAndLifo();
    testBstAgainstArrayModel();
    testSortAndBinarySearch();
    testWaitPriorityAndPromotion();
    testWaitSkipsUnfulfillable();
    testServicePriority();
    testValidationAndCapacity();
    testPersistence();
    std::puts("PASS: 10 core scenarios (dates, intervals, BST model, history, undo, search, queues, services, validation, persistence).");
    return 0;
}
