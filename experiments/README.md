# Chương trình thực nghiệm

Từ thư mục gốc, chạy `make experiments` để biên dịch. Các chương trình dùng trực tiếp `main.cpp` qua `HOTEL_NO_MAIN`.

| Tệp | Nội dung |
|---|---|
| `kiem-chung.cpp` | Đối chiếu lịch theo từng đêm, sau khi nạp và khi phân phòng |
| `minh-hoa.cpp` | Kiểm tra ví dụ sắp xếp, lọc giá, hoàn tác và hàng chờ |
| `do-lich.cpp` | So sánh thời gian quét mảng với hai hình dạng BST |
| `so-sanh.cpp` | Đếm phép so sánh hàng ưu tiên và đo kích thước kiểu dữ liệu |

`results/` lưu số liệu được dùng trong báo cáo. Thời gian đo phụ thuộc máy và tải hệ thống; chạy lại có thể cho số đo khác. Giữ các điều kiện `assert`, không biên dịch với `NDEBUG`.
