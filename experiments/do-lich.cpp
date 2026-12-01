// Bien dich cung thu muc voi main.cpp: c++ -std=c++17 -O2 do-lich.cpp -o do-lich
#define HOTEL_NO_MAIN
#include "main.cpp"
#include <chrono>
#include <cassert>

static Booking a[4095];
static BookingNode *midTree, *rightTree;

static void buildMid(int l, int r) {
    if (l >= r) return;
    int m = (l+r)/2;
    midTree = insertBookingNode(midTree, &a[m]);
    buildMid(l,m);
    buildMid(m+1,r);
}

static bool hit(int mode, int n, int d) {
    if (mode == 0) {
        for (int i=0; i<n; ++i)
            if (a[i].checkIn < d+1 && d < a[i].checkOut) return true;
        return false;
    }
    return intersects(mode==1 ? midTree : rightTree,d,d+1);
}

static void measure(int n) {
    midTree = rightTree = nullptr;
    for (int i=0; i<n; ++i) {
        a[i].roomId = 101;
        a[i].id = i+1;
        a[i].active = true;
        a[i].checkIn = 2*i;
        a[i].checkOut = 2*i+1;
        rightTree = insertBookingNode(rightTree,&a[i]);
    }
    buildMid(0,n);
    const int batch=32760/(2*n)+1;
    double ns[3][9]={};
    for (int mode=0; mode<3; ++mode)
        for (int d=0; d<2*n; ++d)
            assert(hit(mode,n,d)==(d%2==0));
    for (int r=0; r<9; ++r) {
        for (int i=0; i<3; ++i) {
            int mode=(i+r)%3;
            int matches=0;
            auto start=std::chrono::steady_clock::now();
            for (int b=0;b<batch;++b)
                for (int d=0;d<2*n;++d) matches+=hit(mode,n,d);
            auto stop=std::chrono::steady_clock::now();
            assert(matches==batch*n);
            double t=std::chrono::duration<double,std::nano>(stop-start).count()/(2*n*batch);
            int j=r;
            while (j>0 && ns[mode][j-1]>t) { ns[mode][j]=ns[mode][j-1]; --j; }
            ns[mode][j]=t;
        }
    }
    for (int m=0;m<3;++m) {
        std::printf("%d mode %d (%d queries) median %.1f; min %.1f max %.1f\n",
           n,m,2*n*batch,ns[m][4],ns[m][0],ns[m][8]);
    }
    clearTree(midTree);
    clearTree(rightTree);
}
int main() {
    std::puts("0: array, 1: midpoint first, 2: increasing. Times in ns/query");
    for (int n=63; n<=4095; n=4*n+3) measure(n);
}
