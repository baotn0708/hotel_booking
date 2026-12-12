# An Nhiên Hotel · Quản lý đặt phòng bằng C++17

Ứng dụng quản lý 18 phòng trên 3 tầng, lưu lịch đặt, xếp hàng chờ cho khách thường và VIP, xử lý dịch vụ theo độ khẩn và hỗ trợ hoàn tác hủy phòng. Giao diện terminal và máy chủ web dùng chung lớp `Hotel`. Trên web, phòng thực hành cho phép xem các cấu trúc dữ liệu và mô phỏng thuật toán từng bước.

[Xem sơ đồ phòng](preview.jpg) · [Xem cây tìm kiếm lịch đặt](structures-preview.jpg)

## Chạy ứng dụng

Trên macOS hoặc Linux, cài trình biên dịch C++17 và GNU Make. Máy chủ HTTP dùng socket POSIX. Giao diện dùng HTML, CSS và JavaScript thuần. Python 3 chỉ cần cho kiểm thử HTTP.

Từ thư mục gốc của repo, chạy một trong hai lệnh sau. Make tự biên dịch chương trình khi cần.

| Lệnh | Kết quả |
|---|---|
| `make cli` | Mở menu trong terminal. Chọn `0` để lưu và thoát. |
| `make web` | Khởi động máy chủ tại <http://127.0.0.1:8080>. Giữ terminal mở trong khi sử dụng và nhấn `Ctrl+C` để dừng. |

Lệnh `make` biên dịch cả hai chương trình vào `build/`. Nếu cổng 8080 đang bận, chạy `./build/hotel_web --port 8081` sau khi biên dịch.

Có thể biên dịch riêng chương trình terminal và chỉ định file dữ liệu khi chạy.

```sh
c++ -std=c++17 -Wall -Wextra -Wpedantic main.cpp -o hotel
./hotel demo.bin
```

Nếu đang ở thư mục cha của repo, dùng các tham số sau để chỉ định thư mục giao diện và file lưu.

```sh
./hotel_booking/build/hotel_web \
  --web-root ./hotel_booking/web \
  --data ./hotel_booking/web_data.bin
```

## Mã nguồn

| Đường dẫn | Vai trò |
|---|---|
| [main.cpp](main.cpp) | Cấu trúc dữ liệu, lớp `Hotel`, đọc/ghi file và menu terminal |
| [web_server.cpp](web_server.cpp) | Máy chủ HTTP, xử lý tham số và xuất JSON |
| [web/index.html](web/index.html), [web/styles.css](web/styles.css), [web/app.js](web/app.js) | Giao diện lễ tân và các thao tác qua API |
| [web/structures.js](web/structures.js), [web/structures.css](web/structures.css) | Vẽ cấu trúc và mô phỏng thuật toán |
| [tests/core_tests.cpp](tests/core_tests.cpp), [tests/api_tests.py](tests/api_tests.py) | Kiểm thử nghiệp vụ C++ và kiểm thử tích hợp HTTP |
| [Makefile](Makefile) | Biên dịch, chạy chương trình và kiểm thử |

`web_server.cpp` định nghĩa `HOTEL_NO_MAIN` trước khi nạp `main.cpp` để sử dụng lớp `Hotel` và loại phần menu terminal khỏi bản biên dịch máy chủ. Khi biên dịch máy chủ thủ công, chỉ truyền `web_server.cpp` cho trình biên dịch để tránh định nghĩa trùng.

## Cấu trúc dữ liệu và thuật toán

Phần C++ cài đặt các cấu trúc bằng mảng, con trỏ và nút tự định nghĩa. Chuỗi được lưu trong mảng `char[]`. Các thao tác sắp xếp, tìm kiếm và quản lý hàng đợi đều được cài trực tiếp trong [main.cpp](main.cpp).

| Chức năng | Cài đặt | Cách hoạt động |
|---|---|---|
| Sơ đồ phòng | `Room rooms[FLOORS][ROOMS_PER_FLOOR]` | Mỗi hàng là một tầng, mỗi cột là một vị trí phòng. |
| Kiểm tra lịch | `BookingNode`, `intersects` | Mỗi phòng có một BST theo khóa (ngày nhận, ID). `maxOut` lưu ngày trả lớn nhất trong cây con để loại các nhánh không giao nhau. |
| Lọc phòng | `sortRooms`, `lowerRoom`, `Hotel::queryRooms` | Merge sort theo loại, giá và mã phòng. Tìm kiếm nhị phân xác định hai cận giá. Insertion sort sắp kết quả theo giá tăng hoặc giảm. |
| Hàng chờ | `WaitNode`, `ordinaryHead`, `ordinaryTail`, `vipHeap` | Queue liên kết phục vụ khách thường theo FIFO. Max-heap xếp khách VIP theo mức ưu tiên. |
| Lịch sử khách | `Booking`, `bookingHead` | Danh sách liên kết lưu cả lượt còn hiệu lực và đã hủy, từ mới nhất đến cũ nhất. |
| Hoàn tác | `CancelNode`, `cancelTop` | Stack liên kết lưu các lần hủy theo LIFO. Khi khôi phục thành công, lượt đặt trở lại BST. |
| Dịch vụ | `serviceHeap`, `heapPush`, `heapPop` | Max-heap ưu tiên yêu cầu khẩn hơn. Khi độ khẩn bằng nhau, yêu cầu đến trước được xử lý trước. |

### Chi phí xử lý

Gọi R là số phòng, B là số lượt đặt còn hiệu lực của một phòng, N là tổng số lượt trong lịch sử, Q là số khách chờ và S là số yêu cầu dịch vụ.

- Truy cập một ô trong mảng phòng mất O(1). BST không tự cân bằng nên trường hợp xấu nhất mất O(B).
- Sắp xếp phòng ban đầu mất O(R log R). Mỗi lần tìm cận mất O(log R). Sau khi kiểm tra lịch từng phòng, sắp xếp kết quả mất tối đa O(R²).
- Thêm cuối queue thường mất O(1). Thêm hoặc lấy đỉnh heap mất O(log Q) với khách VIP và O(log S) với dịch vụ. Xuất thứ tự ưu tiên từ bản sao heap lần lượt mất O(Q log Q) và O(S log S).
- Xóa một yêu cầu VIP theo ID cần quét và dựng lại heap, tối đa O(Q log Q). Xử lý hàng chờ còn bao gồm tìm phòng và xóa các yêu cầu đã được xếp phòng.
- Tra lịch sử hoặc tìm lượt đặt theo ID mất O(N). Thêm và lấy đỉnh stack mất O(1). Hủy và hoàn tác còn cần tra cứu hoặc cập nhật BST.

## Quy tắc đặt phòng

- Mã phòng chạy từ 101 đến 106, 201 đến 206 và 301 đến 306. Mỗi tầng có hai phòng mỗi loại Standard, Deluxe và Suite.
- Giá cơ bản mỗi đêm lần lượt là 650.000, 950.000 và 1.500.000 đồng. Mỗi tầng cao hơn tăng 50.000 đồng. Phòng thứ hai cùng loại trên một tầng tăng thêm 50.000 đồng.
- Ngày nhập theo `YYYY-MM-DD`, từ năm 2000 đến 2100. Ngày trả phải sau ngày nhận. Hai khoảng `[a,b)` và `[c,d)` giao nhau khi `a < d && c < b`. Khách mới có thể nhận phòng ngay ngày khách trước trả.
- Hàng chờ nhận yêu cầu khi không còn phòng trống phù hợp loại, ngân sách và khoảng ngày. Yêu cầu có ngân sách thấp hơn mọi mức giá sẽ tiếp tục chờ.
- Khi chọn xử lý hàng chờ, hệ thống xét VIP trước, sau đó đến khách thường. Mức VIP cao nhất là 5. Những khách cùng mức được xét theo thứ tự đến. Hệ thống chọn phòng phù hợp rẻ nhất, giữ lại yêu cầu chưa đáp ứng được và tiếp tục xét các khách sau.
- Hoàn tác chỉ xét lần hủy gần nhất. Nếu phòng có lịch mới giao nhau, hệ thống giữ nguyên stack. Lịch sử có hai trạng thái còn hiệu lực và đã hủy. Ứng dụng chưa quản lý thanh toán hay xác nhận nhận/trả phòng thực tế.
- Dịch vụ gắn với phòng. Có thể yêu cầu dọn phòng trước khi khách tới. Hủy hoặc khôi phục lượt đặt không làm thay đổi hàng đợi dịch vụ.
- Tên khách tối đa 80 byte UTF-8. Số điện thoại dài 3–20 ký tự, có ít nhất 3 chữ số và được tra cứu theo chuỗi chính xác. Ghi chú dịch vụ tối đa 160 byte UTF-8.
- Hệ thống lưu tối đa 10.000 lượt đặt, 512 khách chờ và 512 yêu cầu dịch vụ chưa xử lý. ID tăng dần theo từng loại bản ghi.

## Lưu và khôi phục dữ liệu

Mặc định terminal lưu vào `hotel_data.bin`, máy chủ web lưu vào `web_data.bin`. Hai chương trình chạy trong các tiến trình riêng. Để mở dữ liệu terminal trên web, thoát terminal trước rồi chạy `./build/hotel_web --data hotel_data.bin`.

**Mỗi file dữ liệu chỉ nên có một tiến trình ghi tại một thời điểm.** Máy chủ dùng file `.lock` để ngăn hai máy chủ cùng ghi. Chương trình terminal không dùng khóa này.

Sau mỗi thay đổi, chương trình ghi dữ liệu nhị phân vào file tạm rồi dùng `rename` thay file cũ. Định dạng `HDSA0001` dùng số nguyên little-endian và chuỗi có độ dài cố định. Khi nạp, chương trình kiểm tra kích thước, ID, khoảng ngày và trạng thái hoàn tác trên một đối tượng tạm. Các liên kết được dựng lại từ bản ghi và ID. File lưu bao gồm lịch sử, hàng chờ, dịch vụ, các ID tiếp theo và stack hoàn tác.

Nếu ghi thất bại, terminal cho phép lưu lại từ menu. Máy chủ cố nạp lại bản đã lưu gần nhất và dừng nếu khôi phục thất bại. Cơ chế ghi file không gọi `fsync`, vì vậy mất điện có thể làm mất thay đổi mới nhất.

## Phòng thực hành cấu trúc dữ liệu

Mở [Cấu trúc dữ liệu](http://127.0.0.1:8080/#structures) khi máy chủ đang chạy. Chọn **Dữ liệu thật của khách sạn** để xem trạng thái hiện tại hoặc **Bộ minh họa có sẵn** để thực hành với dữ liệu mẫu. Bộ mẫu dùng một đối tượng `Hotel` riêng trong bộ nhớ và không ghi file.

| Màn hình | Thao tác có thể quan sát |
|---|---|
| Mảng 2 chiều | Chọn hàng và cột để xem phòng và độ lệch trong bộ nhớ. |
| BST lịch phòng | Chọn phòng, nhập khoảng ngày rồi xem các nút được duyệt, cách dùng `maxOut` để cắt nhánh và điều kiện chồng lịch. |
| Sắp xếp và tìm kiếm | Theo dõi từng lần trộn và sự thay đổi của `lo`, `mid`, `hi` khi tìm cận dưới. Bước kiểm tra phòng trống nằm ở màn hình BST. |
| Queue thường | Theo dõi `FRONT`, `REAR` và liên kết `next` khi thêm cuối hoặc lấy đầu. |
| Heap VIP và heap dịch vụ | Đối chiếu cây với mảng, xem chỉ số cha/con và từng lần đổi chỗ khi đẩy lên hoặc hạ xuống. |
| Danh sách liên kết | Duyệt từ `HEAD` đến `nullptr` và tìm các lượt đặt theo số điện thoại. |
| Stack hoàn tác | Quan sát `TOP` và kiểm tra xung đột trước khi lấy nút khỏi đỉnh. |

Chọn một nút để xem chi tiết. Dùng **Bước trước**, **Bước tiếp**, **Tự chạy** hoặc **Về đầu** để điều khiển phát lại. Sơ đồ lấy liên kết và thứ tự phần tử từ C++. JavaScript mô phỏng từng bước trên bản sao. Dùng **Tải lại cấu trúc** để cập nhật thay đổi từ cửa sổ khác.

Sơ đồ hiển thị tối đa 120 nút. Nhật ký tìm lịch sử mô tả chi tiết 120 nút đầu và tính kết quả trên toàn bộ danh sách.

## API HTTP

Máy chủ lắng nghe trên `127.0.0.1` và xử lý tuần tự. API trả JSON. Các yêu cầu POST dùng `application/x-www-form-urlencoded`. Lỗi đầu vào hoặc nghiệp vụ trả HTTP 400. Máy chủ dành cho môi trường cục bộ, không có đăng nhập hoặc TLS.

| Endpoint | Tham số |
|---|---|
| `GET /api/health` | Kiểm tra máy chủ |
| `GET /api/state` | `checkIn`, `checkOut`, `type` (0–3), `minPrice`, `maxPrice`, `sort` (`asc` hoặc `desc`) |
| `GET /api/structures` | `demo=0` cho dữ liệu hiện tại hoặc `demo=1` cho bộ minh họa |
| `POST /api/book` | `roomId`, `guest`, `phone`, `checkIn`, `checkOut` |
| `POST /api/cancel` | `bookingId` |
| `POST /api/undo` | Không có tham số |
| `POST /api/wait` | `guest`, `phone`, `checkIn`, `checkOut`, `type`, `maxPrice`, `priority` (0 thường, 1–5 VIP) |
| `POST /api/wait/remove` | `id` |
| `POST /api/wait/process` | Không có tham số |
| `POST /api/service` | `roomId`, `kind` (`cleaning`, `food` hoặc `other`), `note`, `urgency` (1–5) |
| `POST /api/service/process` | Không có tham số |

## Kiểm thử

```sh
make test
make sanitize
```

`make test` chạy kiểm thử C++ và HTTP với dữ liệu tạm. Các tình huống gồm ngày nhuận, biên khoảng ngày, trùng lịch, hủy và hoàn tác, tìm kiếm, ưu tiên VIP, dịch vụ, khôi phục file, dữ liệu lỗi và tính nhất quán của sơ đồ. `make sanitize` chạy bộ kiểm thử C++ với AddressSanitizer và UndefinedBehaviorSanitizer.

### Kịch bản kiểm tra hàng chờ

1. Đặt kín sáu phòng Standard trong cùng một khoảng ngày.
2. Thêm một khách thường và một khách VIP cùng chờ phòng Standard trong khoảng ngày đó.
3. Hủy một lượt Standard rồi chọn **Xếp phòng cho khách chờ**. Khách VIP nhận phòng trước.
4. Hoàn tác lần hủy vừa rồi. Hệ thống báo xung đột vì phòng đã được phân cho khách VIP.
5. Mở phòng thực hành, chọn dữ liệu thật và kiểm tra queue, stack cùng BST của phòng vừa được phân.

## Báo cáo học phần và thực nghiệm

- [Báo cáo PDF](report/DSA-Nhom-8.pdf) và [nguồn LaTeX](report/latex/main.tex).
- [Mã thực nghiệm](experiments/) và [kết quả đo](experiments/results/).
- `make test-examples` chạy đối chứng lịch, ví dụ thao tác và đếm phép so sánh.
- `make experiments` biên dịch cả chương trình đo thời gian; chạy `./build/do-lich` để đo trên máy hiện tại.
- `make report` biên dịch báo cáo vào `build/report/main.pdf`; cần pdfLaTeX và các gói được khai báo trong nguồn.

Báo cáo tập trung vào CLI C++. Máy chủ HTTP và giao diện là phần kết nối thêm với cùng nghiệp vụ.
