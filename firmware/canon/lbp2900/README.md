# AirPrint ESP (ESP32-S3 N16R8)

Biến máy in USB truyền thống (trọng tâm **Canon LBP2900** cùng nhiều dòng máy in USB khác) thành máy in không dây hỗ trợ **AirPrint / IPP**, **giao diện Web Obsidian Cyber Glass hiện đại**, **13 khổ giấy**, **đặt tên máy in tùy chỉnh lưu NVS** và **tự động cập nhật OTA từ GitHub** — chạy hoàn toàn độc lập trên board **ESP32-S3 N16R8**.

- **Phát triển & tùy biến:** [Vũ Tuyển](https://www.facebook.com/TWFyaW9uMDAx)
- **Mã nguồn & bản phát hành:** https://github.com/marion001/ESP32s3_N16R8-AirPrint
- **Quy ước phiên bản:** Tự động theo ngày build (`DD/MM/YYYY`), bắt đầu từ **`11/12/2026`**.

```text
  iOS / macOS / Windows / Android / Trình duyệt
                │  Wi-Fi 2.4 GHz (mDNS + IPP :631 + Web :80)
                ▼
     ┌─────────────────────────────┐
     │     ESP32-S3 N16R8          │  • 8 MB PSRAM: đệm IPP 2 MiB + hàng đợi nén + cache trang
     │     Core 0/1 Song Song      │  • URF/PWG → Dither → Hi-SCoA → USB CAPT
     │     GitHub Auto-OTA         │  • Tự kiểm tra firmware/<hãng>/<model>/version.json
     └─────────────────────────────┘
                │  USB OTG (Full-Speed + 5 V VBUS)
                ▼
         Canon LBP2900 (USB)
```

---

## Điểm nổi bật của bản phát hành

### 1. Giao diện **Obsidian Cyber Glass** hiện đại & nhẹ RAM
- Thiết kế tối sâu hiện đại (`#070B14`), thẻ kính mờ viền ánh sáng xanh ngọc–chàm, thanh điều hướng nổi trên máy tính và bottom dock tiện dụng trên điện thoại; đồng bộ xuyên suốt cả Web UI chính lẫn 4 trang hệ thống (`/setup`, `/network`, `/update`, `/diagnostics`).
- **Tự ẩn mục Quét tài liệu (Scanner)** trên các dòng máy chỉ in như **Canon LBP2900** (tách chunk tải lười trên trình duyệt và không cấp phát bộ đệm PSRAM quét trên ESP32).
- **Đặt tên riêng cho máy in ngay trên Web UI (`Đổi tên`):** lưu vĩnh viễn vào phân vùng NVS và lập tức cập nhật lên **AirPrint / mDNS / IPP** trong mạng LAN mà không cần khởi động lại — dễ dàng phân biệt khi dùng nhiều máy in cùng mạng.

### 2. Tính năng in ấn nâng cao ngay trên trình duyệt
- **Kéo thả tệp (Drag & Drop)** PDF hoặc ảnh trực tiếp lên Bàn in để mở ngay xem trước.
- **In trang thử không dây (`In trang thử`):** tự tạo trang hiệu chuẩn tiếng Việt (khung canh lề, thang 8 mức xám, cỡ chữ 7–18 pt) và gửi thẳng tới máy in mà không cần bấm nút BOOT.
- **In 2 mặt thủ công tiện lợi:** lọc **Tất cả / Trang lẻ / Trang chẵn** kết hợp tùy chọn **Đảo ngược thứ tự** (in mặt lẻ → lật xấp giấy → in mặt chẵn đảo ngược).
- **Ghép nhiều trang trên 1 tờ (N-up):** `1 trang/tờ`, `2 trang/tờ`, `4 trang/tờ` kèm tùy chọn **Kẻ khung viền** xem trước trực tiếp.
- **Tùy chỉnh lề giấy** (*Chuẩn / Sát lề / Rộng +8 mm đóng gáy*) và thanh trượt **Độ đậm mực & Tương phản (`-30` → `+30`)** (giữ nền trắng sạch cho hóa đơn/bản scan mờ).
- **Sao chép nhanh địa chỉ IPP** (`http://<IP>:631/ipp/print`), thống kê phiên in, lọc lịch sử lệnh và tự chia lô tối đa **4 tờ/lô** kèm giải phóng bộ nhớ `pdf.js` cho tài liệu dài.

### 3. Hỗ trợ **13 khổ giấy** cho Canon LBP2900 (Driver CAPT + AirPrint + Web UI)
- **8 khổ văn phòng:** `A4`, `A5`, `A6`, `B5 (JIS)`, `Letter`, `Legal`, `Executive`, `16K (PRC16K)`.
- **5 khổ phong bì & thẻ:** `Phong bì DL`, `Phong bì C5`, `Phong bì #10`, `Monarch`, `Thẻ 3×5"` *(các khổ `Env*` tự bật chế độ sấy phong bì `media_type = 0x05` trong CAPT)*.
- Khớp khổ giấy theo **cả chiều rộng lẫn chiều cao** trong tầng IPP để không nhầm giữa các khổ có chiều dài gần nhau.

### 4. Tối ưu phần cứng ESP32-S3 cho Canon LBP2900 (`04a9:2676`)
- **Đệm đọc trước IPP 2 MiB trong PSRAM** giúp nhận dữ liệu qua Wi-Fi mượt mà ngay cả khi máy in đang kéo giấy hoặc nhận gói lớn từ Windows.
- **Xử lý song song 2 nhân:** nén band Hi-SCoA vào hàng đợi PSRAM 16 slot song song với luồng gửi CAPT qua USB (tự chuyển tuần tự an toàn khi RAM nội thấp).
- **Tái sử dụng `BufLevel`** giữa các band để giảm số lượt hỏi trạng thái USB dư thừa.
- **Tự xử lý hết giấy & chống báo kẹt giấy giả:** giữ bản nén của trang hiện tại trong PSRAM, chờ tối đa **10 phút** để nạp giấy rồi in tiếp đúng trang bị ngắt (tối đa 3 lần thử); xác nhận 2 lần liên tiếp qua `GetExtendedStatus` khi kẹt giấy / mở nắp.

### 5. Tự động cập nhật OTA trực tiếp từ GitHub
- Đọc trực tiếp từ repo GitHub nhánh `main` theo cấu trúc `firmware/<hãng>/<mã-máy>/`:
  - Canon LBP2900: `firmware/canon/lbp2900/version.json` + `firmware/canon/lbp2900/firmware.bin`
- Sau khi kết nối Wi-Fi (trễ 35 giây) và định kỳ mỗi **6 giờ** khi máy rảnh, ESP32 tự so sánh `version.json` theo ngày `DD/MM/YYYY` (hỗ trợ hậu tố `.2`, `.3` nếu phát hành nhiều bản trong ngày).
- Khi có bản mới hơn, mạch tự tải `.bin` qua HTTPS, kiểm tra đúng `profile`, `model`, `project_name`, `version` và **SHA-256**, ghi vào phân vùng dự phòng (`ota_0`/`ota_1`) rồi khởi động lại (giữ nguyên Wi-Fi, IP và tên máy in; tự **Rollback** nếu bản mới lỗi).
- Có thể bật/tắt tự động cập nhật hoặc kiểm tra thủ công tại trang `/update`.

---

## Danh sách máy in được hỗ trợ

Mỗi dòng máy sử dụng một profile firmware riêng (hoặc profile `esp32s3` gộp chung khi phát triển).

### 1. Máy in Laser đơn sắc (chuyên biệt)

| Model máy in | USB VID:PID | Giao thức | Profile (`-e`) | Thư mục OTA Git | Khổ giấy & khả năng | Trạng thái |
|---|---|---|---|---|---|---|
| **Canon LBP2900** | `04a9:2676` | CAPT / Hi-SCoA | `canon` (`airprint_canon`) | `firmware/canon/lbp2900/` | 13 khổ giấy · 300/600 dpi đen trắng, 1 mặt · Không scan | Trọng tâm dự án *(các tối ưu & khổ giấy mới cần thử máy thật)* |
| **HP LaserJet P1006** | `03f0:3e17` | XQX / JBIG (nhúng sẵn HPDL) | `hp` (`airprint_hp`) | `firmware/hp/p1006/` | A4, Letter, A5, A6 · đen trắng, 1 mặt | Hỗ trợ đầy đủ *(A5/A6 cần thử máy thật)* |
| **HP LaserJet P1008** | `03f0:4917` | XQX / JBIG (nhúng sẵn HPDL) | `hp_p1008` (`airprint_hp_p1008`) | `firmware/hp/p1008/` | A4, Letter, A5 · đen trắng, 1 mặt | Thử nghiệm *(cần xác nhận máy thật)* |

### 2. Máy in Canon PIXMA USB (23 dòng — profile `pixma` / `airprint_pixma`)

Driver BJL / BJRaster3 hỗ trợ in màu/đen trắng (300 & 600 dpi, A4 / Letter); các model đa năng hỗ trợ thêm quét eSCL / Web Scan:

| Nhóm dòng | Các model trong mã nguồn (`components/printers/canon_pixma.c`) | USB PID (`VID 04a9`) | Quét (Scanner) |
|---|---|---|---|
| **MG series** | `MG2400`, `MG2500`, `MG2900`, `MG3000` | `176c`, `176d`, `1780`, `180b` | Có |
| **MP series** | `MP230`, `MP250`, `MP270`, `MP280`, `MP490`, `MP493`, `MP495` | `175f`, `173a`, `173b`, `1746`, `173c`, `1757`, `1747` | Có |
| **MX series** | `MX340`, `MX350`, `MX360`, `MX410`, `MX420` | `1741`, `1742`, `174d`, `174e`, `174f` | Có |
| **E / TS series** | `E460`, `E470`, `E3100`, `TS3100` | `1788`, `180c`, `1828`, `1827` | Có |
| **Chỉ in (không scan)** | `iP2700`, `iP2800`, `P200` | Khớp theo tên IEEE 1284 `MDL` | Không |

### 3. Máy in USB chuẩn PCL5 / PostScript (profile `standard` / `airprint_standard`)

- Tự động nhận máy in USB khai báo trong IEEE 1284 `CMD:` các tập lệnh **`PCL`, `PCL5`, `PCL5E`, `PCL5C`** hoặc **`POSTSCRIPT`, `POSTSCRIPT2`, `POSTSCRIPT3`, `PS`** (ví dụ HP LaserJet 1320, P2015, P2055 — đen trắng, 1 mặt, A4 / Letter).

### 4. Các dòng máy CHƯA hỗ trợ

- Máy chỉ dùng **UFR II / UFR II LT** (Canon LBP6030, LBP6230dn, LBP121dn/122dw, LBP151dw).
- Máy chỉ có **PCL6 / PCL XL**, **GDI** độc quyền, hoặc chưa có driver trong `components/printers/` (xem [docs/ADD-PRINTER.md](docs/ADD-PRINTER.md) để tự tích hợp thêm).

---

## Phần cứng tối thiểu

| Thành phần | Yêu cầu |
|---|---|
| Vi điều khiển | **ESP32-S3 N16R8** (16 MB Flash QIO, 8 MB Octal PSRAM), tách riêng cổng UART và USB OTG |
| Nguồn điện | Nguồn **5 V ổn định** (khuyến nghị cấp nguồn 5 V riêng nếu cổng USB máy tính yếu gây sụt áp khi bật Wi-Fi) |
| Cáp kết nối | Cáp dữ liệu nối từ cổng **USB OTG** của ESP sang USB-B máy in (đảm bảo có 5 V VBUS trên cổng OTG) |
| Mạng LAN | Wi-Fi **2.4 GHz**, cùng lớp mạng với thiết bị in, không bật AP Isolation |

---

## Bắt đầu nhanh trong 3 bước

### Bước 1 — Build & đóng gói firmware + `version.json` cho OTA

Yêu cầu: Python 3, Node.js 24 LTS và PlatformIO Core `6.2.0`.

```bash
# Biên dịch bản dành riêng cho Canon LBP2900
pio run -e canon

# Tự động đóng gói ra firmware/canon/lbp2900/ (gồm firmware.bin, version.json, SHA256SUMS...)
python tools/package_firmware.py --env canon
```

*(Thay `canon` bằng `hp`, `hp_p1008`, `pixma` hoặc `standard` tùy dòng máy; dùng `-e esp32s3` cho bản gộp khi phát triển.)*

> **Lưu ý bảo mật:** Mặc định firmware build ra **không chứa Wi-Fi**. Không bao giờ commit `.env`, `src/local_config.h` hoặc phân phối file `.bin` đã nhúng mật khẩu Wi-Fi.

### Bước 2 — Nạp firmware lần đầu qua cổng UART/COM

```bash
python -m pip install esptool pyserial
python tools/flash.py --port COM20 --build-dir firmware/canon/lbp2900
```

*(Thay `COM20` bằng cổng COM thực tế. Sau khi nạp lần đầu, các bản cập nhật sau cùng profile có thể tự tải qua Wi-Fi OTA từ GitHub.)*

### Bước 3 — Cài Wi-Fi, đặt tên máy in & in thử

1. Cấp nguồn ESP32-S3, kết nối điện thoại vào Wi-Fi **`AirPrint-ESP-XXXX`** (mạng mở, không mật khẩu).
2. Mở trình duyệt tới **`http://192.168.4.1/setup`**, chọn mạng Wi-Fi 2.4 GHz nhà bạn và bấm **Lưu và kết nối Wi-Fi**.
3. Mở địa chỉ IP của ESP trên trình duyệt:
   - Bấm **`Đổi tên`** để đặt tên riêng cho máy in trong mạng LAN / AirPrint.
   - Bấm **`In trang thử`** hoặc kéo thả PDF/ảnh vào Bàn in để in ngay.
   - Trên **iOS / macOS:** Chia sẻ → In → chọn tên máy in AirPrint vừa đặt.
   - Trên **Windows:** bấm **Chép** địa chỉ IPP `http://<IP-ESP>:631/ipp/print` rồi thêm máy in với **Microsoft IPP Class Driver** (nên cố định IP tĩnh tại `/network`).

---

## Bảng điều khiển trên board & trang quản trị

### Cách sử dụng nút nhấn (`BOOT` / `GPIO0` hoặc nút ngoài `GPIO4`)

Mạch hỗ trợ thao tác trực tiếp bằng nút **`BOOT` (`GPIO0`)** có sẵn trên board hoặc nối thêm 1 nút nhấn ngoài giữa **`GPIO4` và `GND`** (kích mức thấp, tiện khi đóng vỏ hộp).

| Thao tác nút nhấn | Điều kiện | Tác dụng |
|---|---|---|
| **Nhấn nhanh 1 lần** | Máy đang rảnh | **In trang kiểm tra** (trên Canon LBP2900 và các máy chỉ in). *Nếu gắn máy đa năng PIXMA có scan: bấm 1 lần sẽ quét tài liệu đẩy lên trình duyệt. Nếu có màn hình OLED đang ngủ: lần bấm đầu chỉ đánh thức màn hình.* |
| **Nhấn đúp 2 lần nhanh** | Máy đang rảnh | **In trang kiểm tra** (áp dụng cho mọi dòng máy; nếu chưa cắm máy in thì chạy mô phỏng dry-run và ghi CRC vào log). |
| **Giữ 2 giây** | Khi đang in / quét | **Hủy lệnh in hoặc lệnh quét đang chạy** ngay lập tức. |
| **Giữ 5 giây** | Bất kỳ lúc nào | Mở Wi-Fi thiết lập **`AirPrint-ESP-XXXX`** (`http://192.168.4.1/setup`) và mở khóa quyền **Xóa Wi-Fi bàn giao thiết bị** (hiệu lực **2 phút**). |
| **Giữ 10 giây** | Khi máy đang rảnh | **Khôi phục chế độ IP động (DHCP)** và khởi động lại *(hữu ích khi đặt nhầm IP tĩnh không truy cập được; vẫn giữ nguyên Wi-Fi đã lưu)*. |
| **Giữ `BOOT` + bấm `RST`** | Khi nạp firmware | Đưa ESP32-S3 vào chế độ **Download Mode** thủ công nếu nạp qua cổng COM không tự đồng bộ được. |

*(Ngoài ra chân **`GPIO5`** là nút phụ dự phòng để người dùng tự lập trình thêm trong `on_user_button()` của `src/main.c`; màn hình OLED I2C tùy chọn nối `SDA GPIO42 / SCL GPIO41`.)*

### Bảng màu đèn LED RGB trạng thái (WS2812 trên `GPIO48`)

| Màu & nhịp đèn | Trạng thái | Ý nghĩa |
|---|---|---|
| **Vàng sáng đứng** *(R=255, G=180)* | `LED_WAITING` | Đang chờ — chưa cắm máy in hỗ trợ vào cổng USB OTG |
| **Xanh lá sáng đứng** *(G=255)* | `LED_READY` | Đã nhận máy in (Canon LBP2900) và sẵn sàng nhận lệnh in |
| **Xanh lá nhấp nháy đều** *(250 ms/nhịp)* | `LED_BUSY` | Đang in tài liệu hoặc đang in trang kiểm tra |
| **Xanh dương nháy 5 lần** *(150 ms/nhịp)* | `Identify` | Phản hồi khi bấm nút **Nháy LED** trên Web UI để nhận diện đúng mạch |
| **Đỏ nháy rất nhanh** *(100 ms/nhịp, vài giây)* | `LED_ERROR` | Lỗi tạm thời khi in trang kiểm tra từ nút BOOT |
| **Đỏ nháy 5 lần → nghỉ 2 giây (lặp lại)** *(150 ms/nhịp)* | `LED_RECOVERY_REQUIRED` | **Lỗi giao thức USB / CAPT treo cần khôi phục** *(ưu tiên cao nhất)* — tắt rồi bật lại máy in Canon hoặc rút cắm lại cáp USB |

*(Lưu ý: nếu trên board ESP32-S3 thực tế thấy màu **xanh lá** và **đỏ** đổi chỗ cho nhau thì do chip LED WS2812 hàn trên board dùng thứ tự kênh `RGB` thay vì `GRB`; nhịp nháy và ý nghĩa vẫn giữ nguyên như bảng trên.)*

### Các trang quản trị tích hợp trên ESP

| Đường dẫn | Chức năng |
|---|---|
| `/` | Giao diện chính: trạng thái máy in, đổi tên máy in, kéo thả in nhanh, kho tệp & biên tập trang |
| `/setup` | Kết nối / đổi mạng Wi-Fi 2.4 GHz, đặt lại Wi-Fi bàn giao thiết bị |
| `/network` | Chuyển đổi IP động (DHCP) và IP tĩnh |
| `/update` | Kiểm tra `version.json` trên GitHub, bật/tắt tự động cập nhật OTA và cài đặt qua Wi-Fi |
| `/diagnostics` | Xem trực tiếp và tải nhật ký hệ thống (`/diagnostics.txt`) / core dump |

---

## Mở rộng thêm máy in USB khác

Kiến trúc driver được tách riêng tại `components/printers/` theo giao diện `printer_driver_t`. Xem hướng dẫn chi tiết từng bước và danh mục nguồn driver mã nguồn mở (Brother `brlaser`, HP `foo2zjs`, Samsung `SpliX`, Epson `ESC/P-R`, máy in nhiệt `ESC/POS` / `TSPL`) tại:

- **[Hướng dẫn tra cứu và tự tích hợp máy in mới (docs/ADD-PRINTER.md)](docs/ADD-PRINTER.md)**
- [Ghi chú các dòng máy đời cũ (docs/LEGACY-PRINTER-REFERENCES.md)](docs/LEGACY-PRINTER-REFERENCES.md)

---

## Kiểm thử & phạm vi xác nhận

```bash
# Kiểm tra giao diện nhúng của thiết bị (/setup, /network, /update, /diagnostics)
node tools/test_device_pages.mjs

# Kiểm tra TypeScript, Svelte và 29 unit test Web UI
npm --prefix web run check
node --test web/tests/*.test.ts

# Kiểm tra bộ driver C native (trên môi trường có gcc & make)
make -C host all
ASAN_OPTIONS=detect_leaks=0 host/capt_host
python tools/test_capt_ipp.py
```

**Phạm vi kiểm chứng:** Mạch ESP32-S3 N16R8 đã được kiểm chứng khởi động, Wi-Fi, Web UI, NVS lưu tên máy in và nguồn GitHub OTA; tuy nhiên chưa gắn máy in Canon LBP2900 vật lý trong môi trường phát triển. Các khổ giấy mới mở rộng (đặc biệt A6, B5, Legal, phong bì, thẻ 3×5") và đường ống nén song song cần được thử kéo giấy thực tế trên máy in thật. Nếu gặp sự cố, hãy tải `/diagnostics.txt` trước khi rút nguồn.

---

## Bản quyền & nguồn tham khảo

- Firmware tổng hợp phân phối theo giấy phép **GNU GPL-3.0-or-later** ([LICENSE](LICENSE)).
- Giữ nguyên thông báo bản quyền MIT của dự án nền tảng [ngxson/esp32-usb-to-airprint](https://github.com/ngxson/esp32-usb-to-airprint) ([LICENSE.upstream-MIT](LICENSE.upstream-MIT)).
- Phần CAPT/Hi-SCoA kế thừa từ [ValdikSS/captdriver](https://github.com/ValdikSS/captdriver/tree/val) (xem `components/capt/UPSTREAM.md`); phần JBIG/XQX tham chiếu `components/xqx/UPSTREAM.md`.
- Dự án độc lập, không liên kết hay được chứng nhận bởi Canon hoặc HP.
