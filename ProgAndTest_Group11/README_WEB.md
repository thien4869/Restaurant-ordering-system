# NutriBite – Group 11 Web Frontend

Bản giao diện HTML/CSS/JavaScript độc lập được mở rộng từ `TV1_Menu_Web_HTML_CSS.zip`, theo phân công TV1–TV5 và `CONVENTIONS.md` ngày 23/11/2026. Giữ màu sắc, hình ảnh, bố cục và ba trang TV1; bổ sung điều hướng, các trang còn thiếu và dữ liệu demo dùng chung. Không sửa mã C++ hoặc GitHub gốc.

## Khởi động

Giải nén ZIP; mở thư mục ProgAndTest_Group11 bằng VS Code và dùng Live Server tại `index.html`. Hoặc chạy `py -m http.server 8000` (Windows), hay `python -m http.server 8000`, rồi mở <http://localhost:8000/index.html>. Dùng cùng host và port khi chuyển trang. Không khuyến nghị mở bằng file:// vì localStorage và Web Crypto phụ thuộc trình duyệt/origin. Không cần npm, build hay kết nối Internet.

| Role | Email | Demo password |
|---|---|---|
| Customer | customer@demo.com | Customer12345 |
| Administrator | admin@demo.com | Admin12345 |

Chọn đúng Account type. Guest được duyệt menu; cần đăng nhập customer để đặt hàng. Tài khoản demo được khởi tạo khi đăng nhập hoặc đăng ký lần đầu.

## Phân chia

| TV | Pages dưới src/presentation | Nội dung |
|---|---|---|
| TV1 | customer/menu/menu.html; customer/menu/dish_detail.html; admin/dishes/manage_dishes.html | Menu, tìm kiếm, sắp xếp, phân trang, chi tiết, quản lý món (thêm/sửa/xóa trong popup) |
| TV2 | customer/cart/cart.html; customer/checkout/checkout.html; customer/checkout/order_confirmation.html | Giỏ hàng, phí giao hàng, checkout, thanh toán giả lập, xác nhận đơn |
| TV3 | customer/account/login.html; register.html; forgot_password.html; profile.html | Đăng nhập/đăng ký, hồ sơ, đăng xuất, giao diện yêu cầu khôi phục mật khẩu |
| TV4 | customer/orders/history.html; customer/orders/order_detail.html; admin/orders/manage_orders.html; admin/orders/order_detail.html | Lịch sử/chi tiết/theo dõi/hủy đơn, quản trị trạng thái |
| TV5 | admin/users/manage_users.html; assets/css/group11.css; assets/js/group11.js | Quản lý khách hàng, điều hướng và controller dùng chung |

`assets/css/style.css` và `assets/js/app.js` được kế thừa từ TV1 và điều chỉnh để chia sẻ session/giỏ hàng. `assets/css/group11.css` mở rộng các component UI; `assets/js/group11.js` là nghiệp vụ demo dùng chung. Dữ liệu seed và ảnh TV1 được giữ lại. Các danh sách mới phân trang 20 dòng; Admin chỉ có Menu, Orders, Users theo quy ước. Không thêm dashboard ngoài phạm vi.

## Kịch bản demo

1. Đăng nhập Customer, tìm món, thêm vào giỏ, sửa số lượng, checkout. Chọn STANDARD/EXPRESS/PICKUP và CASH/ONLINE. Phí giao hàng mô phỏng quy tắc TV2; địa chỉ nhập thủ công. Online có lựa chọn success/failure để demo. Khi thất bại không tạo đơn và giữ giỏ.
2. Xem mã đơn ORD-YYYYMMDD-NNNN, lịch sử, chi tiết, theo dõi. Hủy chỉ khi NEW.
3. Đăng xuất, đăng nhập Administrator, vào Orders và đổi NEW → CONFIRMED → IN_TRANSIT → COMPLETED. Có thể hủy NEW. Customer xem lại trạng thái sau khi đăng nhập lại. Tiền mặt chuyển PAID khi COMPLETED là quyết định demo.
4. Admin vào Users để tìm kiếm, sửa hoặc xóa tài khoản khách hàng (không xóa tài khoản đã có lịch sử đơn). Vào Menu để quản lý món. Món đã xuất hiện trong đơn được giữ lại và chuyển DISCONTINUED nếu xóa.

## Lưu ý và giới hạn

- Đây là **frontend prototype**, không phải backend tích hợp. Mọi dữ liệu/session chỉ lưu trong localStorage, có thể sửa qua DevTools. Không dùng thông tin thật, không triển khai công khai như hệ thống có bảo mật. Mật khẩu demo/đăng ký được băm bằng Web Crypto PBKDF2; việc phân quyền vẫn chỉ là mô phỏng ở trình duyệt.
- Forgot password là giao diện xem trước: không gửi email hoặc đổi mật khẩu khi chưa có xác thực phía server. Không có cổng thanh toán/refund thật. Địa chỉ không kiểm tra danh mục hành chính. Giá và phí demo phải được tính lại trong C++ Service khi tích hợp.
- Không có dữ liệu đồng bộ giữa trình duyệt, thiết bị hay port khác nhau. Xóa site data của địa chỉ demo sẽ khôi phục dữ liệu ban đầu khi tải lại. Không xóa dữ liệu trang khác.
- Gói này đã ghép các file web vào ProgAndTest_Group11, giữ nguyên code C++, SQL, submissions, tests và README gốc. CMakeLists.txt chỉ được chỉnh để hỗ trợ hai tên target SQLite. Làm PR theo quy ước, không push trực tiếp main.

## Kiểm tra thực hiện

- 16 file HTML (15 trang nghiệp vụ + index); 173 đường dẫn tĩnh tương đối được kiểm tra tồn tại; 5 lượt kiểm tra cú pháp JavaScript (2 file JS và 3 script inline TV1): đạt.
- `node tests/frontend_smoke.cjs`: kiểm tra logic với Node VM và DOM mô phỏng (seed, đăng nhập qua đối chiếu hash, chặn guest, số lượng, giá giảm, phí vận chuyển, checkout thất bại/thành công, snapshot đơn, xóa giỏ và tách giỏ theo tài khoản): đạt.
- Chromium của môi trường kiểm tra chặn điều hướng trang cục bộ (`ERR_BLOCKED_BY_ADMINISTRATOR`), nên chưa xác nhận render, responsive hoặc toàn bộ E2E trên trình duyệt. Chạy kịch bản demo bên trên bằng Live Server để kiểm tra trước khi nộp. Chưa kiểm thử C++/API vì chưa tích hợp.
