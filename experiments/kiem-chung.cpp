// Bien dich voi C++17, khong dinh nghia NDEBUG.
#define HOTEL_NO_MAIN
#include "main.cpp"
#include <cassert>

static void checkNights(Hotel& h, int mask, int phase) {
    static int freeCount[3]={}, errors[3]={}, cases[3]={};
    for (int s=0;s<8;++s) for (int e=s+1;e<=8;++e) {
        bool empty=true;
        for (int d=s;d<e;++d) if (mask & (1<<d)) empty=false;
        ++cases[phase];
        if (empty) ++freeCount[phase];
        if (empty!=h.available(101,s,e)) ++errors[phase];
    }
    if (cases[phase]==(phase==0?256:255)*36) {
        std::printf("phase %d  total %d  free %d  busy %d  errors %d\n",
            phase,cases[phase],freeCount[phase],cases[phase]-freeCount[phase],errors[phase]);
        assert(errors[phase]==0);
    }
}

static void exhaustive() {
    const int order[]={3,1,5,0,2,4,6,7};
    for (int mask=0;mask<256;++mask) {
        Hotel h;
        int first=-1;
        for (int i=0;i<8;++i) {
            int d=order[i];
            if (mask & (1<<d)) {
                assert(h.book(101,"A","123",d,d+1).ok);
                if (first<0) first=d;
            }
        }
        checkNights(h,mask,0);
        if (!mask) continue;
        assert(h.cancel(1).ok);
        checkNights(h,mask^(1<<first),1);
        assert(h.undo().ok);
        checkNights(h,mask,2);
    }
}

static void allocate() {
    Hotel h;
    assert(h.book(101,"X","123",10,12).ok);
    assert(h.book(102,"Y","124",10,12).ok);
    assert(h.book(201,"Z","125",10,12).ok);
    assert(h.enqueueWait("A","456",10,12,1,700000,5).ok);
    assert(h.enqueueWait("B","457",10,12,1,650000,0).ok);
    assert(h.cancel(1).ok && h.cancel(2).ok);
    Result r=h.processWaitlist();
    WaitRequest rest[2];
    assert(r.ok && r.id==1 && h.copyWaits(rest,2)==1);
    assert(!std::strcmp(h.bookingHead->guest,"A") && h.bookingHead->roomId==101);
    assert(!std::strcmp(rest[0].guest,"B") && h.available(102,10,12));
    std::printf("allocated %d  A %d  waiting %s  free 102\n",r.id,h.bookingHead->roomId,rest[0].guest);
}

static int levels(const BookingNode* u) {
    if (!u) return 0;
    int a=levels(u->left), b=levels(u->right);
    return 1+(a>b?a:b);
}

static void middle(Hotel& h, int l, int r) {
    if (l>=r) return;
    int i=(l+r)/2;
    assert(h.book(101,"A","123",2*i,2*i+1).ok);
    middle(h,l,i);
    middle(h,i+1,r);
}

static void reload(int n,const char* file) {
    Hotel before,after;
    middle(before,0,n);
    assert(before.save(file).ok && after.load(file).ok);
    for (int i=0;i<2*n;++i)
        assert(before.available(101,i,i+1)==after.available(101,i,i+1));
    std::printf("%d orders: levels %d -> %d, %d checks\n",n,
        levels(before.inspectTree(101)),levels(after.inspectTree(101)),2*n);
    std::remove(file);
}

int main(int argc,char** argv) {
    exhaustive();
    allocate();
    if (argc==2) {
        FILE *p=std::fopen(argv[1],"wbx");
        if (!p) return 1;
        std::fclose(p);
        std::remove(argv[1]);
        for (int n=63;n<=4095;n=4*n+3) reload(n,argv[1]);
    }
}
