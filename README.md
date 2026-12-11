# AirPrint ESP

Biến máy in USB truyền thống (**Canon LBP2900** và một số dòng máy in USB khác) thành máy in không dây hỗ trợ **AirPrint / IPP** và **giao diện in trực tiếp trên trình duyệt**, chạy hoàn toàn độc lập trên board **ESP32-S3 N16R8**.

```text
  iOS / macOS / Windows / Android / Web
                │  Wi-Fi 2.4 GHz (mDNS + IPP :631 + Web :80)
                ▼
     ┌─────────────────────────┐
     │   ESP32-S3 N16R8        │  • 8 MB PSRAM: đệm IPP + hàng đợi nén + cache trang
     │   Core 0/1 Song Song    │  • Giải mã URF/PWG → Dither → Nén Hi-SCoA → USB CAPT
     └─────────────────────────┘
                │  USB OTG (Full-Speed + 5 V VBUS)
                ▼
         Canon LBP2900 (USB)
```

---

## Điểm nổi bật của bản firmware

- **Cắm là chạy, không cần PC trung gian:** tự phát sóng Wi-Fi thiết lập **`AirPrint-ESP-XXXX`** khi chưa có cấu hình mạng, cài đặt hoàn toàn trên điện thoại qua `http://192.168.4.1/setup`.
- **Thiết kế tối ưu cho Canon LBP2900 (`04a9:2676`):**
  - **Bộ đệm đọc trước IPP 2 MiB trong PSRAM** giúp nhận dữ liệu qua Wi-Fi mượt mà ngay cả khi máy in đang kéo giấy hoặc nhận gói lớn từ Windows.
  - **Xử lý song song 2 nhân:** một luồng nén band Hi-SCoA vào hàng đợi PSRAM (16 slot), luồng còn lại đẩy gói CAPT qua USB độc lập (tự động chuyển sang chế độ tuần tự nếu RAM nội thấp).
  - **Giảm tải hỏi trạng thái USB:** tái sử dụng `BufLevel` giữa các band trong cùng một trang, hạn chế round-trip `GetBasicStatus` dư thừa.
  - **Tiết kiệm RAM nội:** đẩy các bộ đệm HTTP/IPP (`conn_t`, `pipe_t`, HTML) và vùng đệm nén sang PSRAM.
- **Tự xử lý hết giấy & chống báo kẹt giấy giả:**
  - Khi **hết giấy**, ESP giữ bản nén của trang hiện tại trong PSRAM, chờ tối đa **10 phút** để nạp giấy và bấm nút trên máy in, sau đó tự in tiếp đúng trang bị ngắt (tối đa 3 lần thử).
  - Khi **kẹt giấy / mở nắp**, xác nhận 2 lần liên tiếp qua `GetExtendedStatus` trước khi dừng lệnh an toàn và nhả phiên CAPT.
- **Giao diện Web nhúng tối ưu cho điện thoại:** xem trước bản in, chọn khổ giấy (A4 / Letter / A5 / A6), tự giải phóng bộ nhớ `pdf.js` sau từng trang và tự chia lô tối đa **4 trang/lô** với tài liệu PDF dài.

---

## Phần cứng tối thiểu

| Thành phần | Yêu cầu |
|---|---|
| Vi điều khiển | **ESP32-S3 N16R8** (16 MB Flash QIO, 8 MB Octal PSRAM), tách riêng cổng UART và USB OTG |
| Nguồn điện | Adapter 5 V ổn định cho board ESP32-S3; máy in dùng nguồn riêng |
| Cáp kết nối | Cáp dữ liệu nối từ cổng **USB OTG** của ESP sang USB-B máy in (bảo đảm cấp đủ 5 V VBUS) |
| Mạng LAN | Wi-Fi **2.4 GHz**, cùng lớp mạng với thiết bị in, không bật AP Isolation |

---

## Bắt đầu nhanh trong 3 bước

### Bước 1 — Build & đóng gói firmware (trên máy tính)

Yêu cầu: Python 3, Node.js 24 LTS và PlatformIO Core `6.2.0`.

```bash
# Biên dịch bản dành riêng cho Canon LBP2900
pio run -e canon
python tools/package_firmware.py --env canon --out firmware/canon
```

Các profile build khác có sẵn trong `platformio.ini`:

| Môi trường (`-e`) | Dòng máy in | App ID |
|---|---|---|
| `canon` | Canon LBP2900 (CAPT 600 dpi, đen trắng, 1 mặt) | `airprint_canon` |
| `hp` | HP LaserJet P1006 (XQX/JBIG, nhúng sẵn HPDL) | `airprint_hp` |
| `hp_p1008` | HP LaserJet P1008 (thử nghiệm) | `airprint_hp_p1008` |
| `pixma` | Các dòng Canon PIXMA USB (BJL) | `airprint_pixma` |
| `standard` | Máy USB hỗ trợ PCL5 / PostScript (thử nghiệm) | `airprint_standard` |

> **Lưu ý bảo mật:** Mặc định firmware build ra **không chứa Wi-Fi**. Nếu tự tạo file `.env` cục bộ, tuyệt đối không commit `.env`, `src/local_config.h` hoặc phân phối file `.bin` đã nhúng mật khẩu.

### Bước 2 — Nạp firmware qua cổng UART/COM

```bash
python -m pip install esptool pyserial
python tools/flash.py --port COM5 --build-dir firmware/canon
```

*(Thay `COM5` bằng cổng COM thực tế. Chuyển đổi giữa các profile khác `project_name` luôn phải nạp qua cáp USB.)*

### Bước 3 — Cài Wi-Fi & in thử

1. Cấp nguồn ESP32-S3, dùng điện thoại kết nối Wi-Fi **`AirPrint-ESP-XXXX`** (mạng mở, không mật khẩu).
2. Mở trình duyệt tới **`http://192.168.4.1/setup`**, chọn mạng Wi-Fi 2.4 GHz nhà bạn và bấm **Kết nối Wi-Fi**.
3. Cắm máy in vào cổng **USB OTG**, bật máy in rồi bấm nút **BOOT** 1 lần để in trang kiểm tra.
4. Truy cập địa chỉ IP của ESP trên trình duyệt để in tài liệu hoặc in trực tiếp qua:
   - **iOS / macOS:** Chia sẻ → In → chọn máy in AirPrint.
   - **Windows:** Thêm máy in IPP tại `http://<IP-ESP>:631/ipp/print` với **Microsoft IPP Class Driver** (nên cố định IP tĩnh tại mục `/network`).

---

## Bảng điều khiển nhanh trên board

### Nút nhấn `BOOT` (sau khi ESP đã khởi động xong)

| Thao tác | Tác dụng |
|---|---|
| Nhấn nhanh 1 lần | In trang kiểm tra (test page) |
| Giữ **2 giây** | Hủy lệnh in đang chạy |
| Giữ **5 giây** | Mở cửa sổ thiết lập Wi-Fi / xác nhận cập nhật OTA (hiệu lực 2 phút) |
| Giữ **10 giây** | Khôi phục chế độ IP động (DHCP), giữ nguyên Wi-Fi đã lưu |

### Đèn RGB trạng thái (mặc định GPIO48)

| Trạng thái đèn | Ý nghĩa |
|---|---|
| Xanh đứng | Sẵn sàng nhận lệnh |
| Xanh nháy | Đang in |
| Đỏ nháy nhanh | Lỗi tạm thời khi in trang kiểm tra |
| Đỏ nháy 5 lần → nghỉ 2 giây (lặp) | Lỗi giao thức chưa phục hồi được — tắt bật máy in hoặc rút cắm lại USB |

### Các trang quản trị tích hợp trên ESP

| Đường dẫn | Chức năng |
|---|---|
| `/` | Giao diện chính: trạng thái máy in, tải tệp & in, xử lý tài liệu |
| `/setup` | Kết nối / đổi mạng Wi-Fi 2.4 GHz, bàn giao thiết bị |
| `/network` | Chuyển đổi IP động (DHCP) và IP tĩnh |
| `/update` | Kiểm tra phiên bản và cập nhật firmware qua Wi-Fi (OTA) |
| `/diagnostics` | Xem trực tiếp và tải nhật ký hệ thống (`/diagnostics.txt`) / core dump |

---

## Kiểm thử & phạm vi xác nhận

```bash
# Kiểm tra giao diện nhúng của thiết bị
node tools/test_device_pages.mjs

# Kiểm tra TypeScript, Svelte và unit test web
npm --prefix web run check
node --test web/tests/*.test.ts

# Kiểm tra bộ driver C native (trên môi trường có gcc & make)
make -C host all
ASAN_OPTIONS=detect_leaks=0 host/capt_host
python tools/test_capt_ipp.py
```

**Phạm vi kiểm chứng:** Môi trường phát triển không gắn sẵn board ESP32-S3 hay máy in vật lý. Các tính năng mới (đệm đọc trước IPP cho Canon, đường ống nén/gửi song song 2 nhân, tối ưu polling CAPT, khổ A5/A6 và in chia lô trên web) đã vượt qua kiểm tra biên dịch/tự động, nhưng cần được thử trực tiếp trên máy in thật của bạn để đánh giá tốc độ, chất lượng bản in và độ ổn định lâu dài. Nếu gặp sự cố, hãy tải `/diagnostics.txt` trước khi rút nguồn.

---

## Bản quyền & nguồn tham khảo

- Firmware tổng hợp phân phối theo giấy phép **GNU GPL-3.0-or-later** ([LICENSE](LICENSE)).
- Giữ nguyên thông báo bản quyền MIT của dự án nền tảng [ngxson/esp32-usb-to-airprint](https://github.com/ngxson/esp32-usb-to-airprint) ([LICENSE.upstream-MIT](LICENSE.upstream-MIT)).
- Phần CAPT/Hi-SCoA kế thừa từ [ValdikSS/captdriver](https://github.com/ValdikSS/captdriver/tree/val) (xem `components/capt/UPSTREAM.md`); phần JBIG/XQX tham chiếu `components/xqx/UPSTREAM.md`.
- Dự án độc lập, không liên kết hay được chứng nhận bởi Canon hoặc HP.
