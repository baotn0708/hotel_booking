# Quản lý đặt phòng khách sạn bằng C++17

Chương trình dòng lệnh nằm trong `main.cpp`, tự cài đặt các cấu trúc dữ liệu bằng mảng và con trỏ.

```sh
make cli
# hoặc
c++ -std=c++17 -O2 main.cpp -o hotel
./hotel hotel_data.bin
```

Dữ liệu gồm lịch sử đặt phòng, BST theo từng phòng, hàng chờ, hàng dịch vụ và stack hoàn tác. Ngày nhập theo `YYYY-MM-DD`.
