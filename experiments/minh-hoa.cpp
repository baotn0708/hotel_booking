// Doi chieu cac vi du trong bao cao voi chuong trinh C++.
#define HOTEL_NO_MAIN
#include "main.cpp"
#include <cassert>
#include <cstdio>
#include <cstring>
int main() {
    Hotel h;
    Room* a[4]={h.findRoom(202),h.findRoom(101),h.findRoom(201),h.findRoom(102)};
    Room* tmp[4]; sortRooms(a,tmp,0,4);
    const int sorted[4]={101,102,201,202};
    for(int i=0;i<4;++i) assert(a[i]->id==sorted[i]);
    std::puts("Tron: 101 102 201 202");
    int in=0,out=0; assert(parseDate("2026-12-10",in)); assert(parseDate("2026-12-13",out));
    Result b=h.book(101,"Guest","0901234567",in,out);assert(b.ok);
    Room* found[18];const int n=h.queryRooms(in,out,1,650000,750000,true,found,18);
    const int expected[4]={202,301,102,201};assert(n==4);
    for(int i=0;i<n;++i)assert(found[i]->id==expected[i]);
    std::puts("Loc va sap giam: 202 301 102 201");
    Booking* record=h.findBooking(b.id);assert(record && record->active);
    assert(h.cancel(b.id).ok);assert(h.findBooking(b.id)==record && !record->active);
    assert(h.undo().ok);assert(h.findBooking(b.id)==record && record->active);
    std::puts("Huy va hoan tac: giu nguyen ban ghi lich su");
    Hotel q;int first=0;
    for(int f=1;f<=3;++f)for(int r=1;r<=6;++r){
        Result k=q.book(100*f+r,"Full","0901234567",in,out);assert(k.ok);
        if(f==1 && r==1)first=k.id;
    }
    assert(q.enqueueWait("A","0901111111",in,out,3,2000000,5).ok);
    assert(q.enqueueWait("B","0902222222",in,out,1,700000,0).ok);
    assert(q.enqueueWait("C","0903333333",in,out,1,650000,0).ok);
    assert(q.cancel(first).ok);assert(q.processWaitlist().ok);
    WaitRequest waits[3];assert(q.copyWaits(waits,3)==2);
    assert(std::strcmp(waits[0].guest,"A")==0 && std::strcmp(waits[1].guest,"C")==0);
    bool assigned=false;
    for(Booking* p=q.bookingHead;p;p=p->next)if(p->active && std::strcmp(p->guest,"B")==0){assert(p->roomId==101);assigned=true;}
    assert(assigned);std::puts("Phan phong: B nhan 101; A va C tiep tuc cho");
}
