#define HOTEL_NO_MAIN
#include "main.cpp"
#include <cassert>
struct Item { ServiceRequest s; };
static long long comparisons;
static bool higher(const Item& a,const Item& b){
    ++comparisons;
    return higher(a.s,b.s);
}
static void compare(int n){
    static Item heap[MAX_PENDING], raw[MAX_PENDING];
    int m=0;
    comparisons=0;
    for(int i=0;i<n;++i){
        Item x={};
        x.s.id=i+1; x.s.roomId=101; x.s.urgency=1+i%5; x.s.sequence=i+1;
        std::strcpy(x.s.kind,"cleaning");
        raw[i]=x;
        heapPush(heap,m,x);
    }
    long long push=comparisons;
    int out[MAX_PENDING];
    for(int j=0;j<n;++j) out[j]=heapPop(heap,m).s.id;
    long long total=comparisons;
    comparisons=0;
    for(int j=0;j<n;++j){
        int best=0;
        for(int i=1;i<n-j;++i) if(higher(raw[i],raw[best])) best=i;
        assert(raw[best].s.id==out[j]);
        raw[best]=raw[n-j-1];
    }
    assert(comparisons==n*(n-1)/2);
    std::printf("%d %lld %lld %lld %lld\n",n,push,total-push,total,comparisons);
}
int main(){
    std::puts("n heap_insert heap_remove heap_total array_total");
    for(int n=8;n<=512;n*=2) compare(n);
    std::printf("Room %zu Booking %zu BookingNode %zu CancelNode %zu\n",
        sizeof(Room),sizeof(Booking),sizeof(BookingNode),sizeof(CancelNode));
    std::printf("WaitNode %zu WaitRequest %zu ServiceRequest %zu pointer %zu\n",
        sizeof(WaitNode),sizeof(WaitRequest),sizeof(ServiceRequest),sizeof(Booking*));
}
