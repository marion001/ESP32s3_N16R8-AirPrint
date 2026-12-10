# AirPrint ESP — ESP32-S3 Print Server cho Canon LBP2900 & HP P1006

Print server Wi-Fi nhỏ gọn chạy trên **ESP32-S3 N16R8**, hỗ trợ **AirPrint / IPP** và giao diện web nhúng cho máy in USB (trọng tâm là **Canon LBP2900** và **HP LaserJet P1006**).

Phát triển từ [ngxson/esp32-usb-to-airprint](https://github.com/ngxson/esp32-usb-to-airprint) và driver CAPT/Hi-SCoA chuyển từ [ValdikSS/captdriver (nhánh val)](https://github.com/ValdikSS/captdriver/tree/val).

---

## Các bản firmware (profile)

Mỗi board ESP32-S3 dùng một bản firmware tương ứng với dòng máy in:

| Profile (`pio -e`) | Máy in / điều kiện | Ghi chú |
|---|---|---|
| `canon` | **Canon LBP2900** (`04a9:2676`) | CAPT / Hi-SCoA, đen trắng 600 dpi, một mặt, A4 / Letter / A5 / A6 |
| `hp` | **HP LaserJet P1006** (`03f0:3e17`) | XQX / JBIG, nhúng sẵn firmware khởi động HPDL (222.891 byte) |
| `hp_p1008` | HP LaserJet P1008 | Bản thử nghiệm riêng |
| `pixma` | Các dòng Canon PIXMA USB (23 dòng) | Driver BJL có sẵn từ upstream |
| `standard` | Máy USB có PCL5 hoặc PostScript (HP 1320, P2015, P2055…) | Thử nghiệm, đen trắng một mặt A4 / Letter |
| `esp32s3` | Profile `all` (phát triển) | Gộp các driver để kiểm thử |

> Không hỗ trợ máy chỉ có UFR II / UFR II LT, GDI hoặc chỉ có PCL6 / PCL XL.
> Mỗi profile có `project_name` riêng (`airprint_canon`, `airprint_hp`, …) nên chuyển đổi giữa các profile cần nạp qua cáp **USB** (OTA không cho nạp chéo profile).

---

## Yêu cầu phần cứng

- Board **ESP32-S3 N16R8** (16 MB Flash QIO, 8 MB octal PSRAM), có cổng **UART/COM** và cổng **USB OTG** riêng.
- Nguồn 5 V ổn định cho ESP32-S3; máy in dùng nguồn điện riêng.
- Cáp nối từ cổng **USB OTG** của ESP32-S3 sang cổng USB-B máy in, bảo đảm có **VBUS 5 V** (không nối tắt hai nguồn USB khác nhau).
- Mạng **Wi-Fi 2.4 GHz**, điện thoại/máy tính cùng LAN và không bật AP isolation để nhận diện mDNS/AirPrint.

---

## Tính năng và các tối ưu hiện có

### In ấn & hiệu năng (Canon LBP2900)
- **AirPrint / IPP & Web UI:** nhận luồng URF/PWG trực tiếp từ iOS, macOS, Windows, Android hoặc tải PDF/ảnh lên giao diện web của ESP; quảng bá Bonjour/mDNS.
- **Đệm đọc trước IPP trong PSRAM (tối đa 2 MiB):** tách luồng nhận TCP/HTTP khỏi luồng truyền USB CAPT để giảm nghẽn khi máy in đang kéo giấy hoặc nhận các chunk lớn 512 KiB / 1 MiB từ Windows.
- **Đường ống song song 2 nhân ESP32-S3:** tác vụ sản xuất giải mã raster + dither + nén Hi-SCoA đẩy band nén vào hàng đợi PSRAM (16 slot), trong khi tác vụ gửi USB CAPT đọc từ hàng đợi và truyền sang máy in (tự động chuyển về chế độ tuần tự nếu RAM nội thấp).
- **Giảm polling USB thừa:** giữ trạng thái `BufLevel` và bộ đếm chu kỳ hỏi trạng thái xuyên suốt các band trong cùng một trang thay vì hỏi `GetBasicStatus` lặp lại ở đầu mỗi band.
- **Tiết kiệm RAM nội:** các bộ đệm HTTP/IPP lớn (`conn_t`, `pipe_t`, buffer HTML/CAPT) được cấp phát ưu tiên trong PSRAM.
- **Tối ưu RAM trình duyệt web:** khi in PDF nhiều trang từ điện thoại/máy tính, giao diện web tự giải phóng bộ nhớ trang `pdf.js` ngay sau khi render và chia lô tối đa **4 trang/lô** (giữ đúng thứ tự bộ khi in nhiều bản).

### Xử lý hết giấy, kẹt giấy & cảnh báo
- **Hết giấy (Canon LBP2900):** firmware lưu tạm các band nén của trang hiện tại vào PSRAM (tối đa 160 band), bật đèn báo hết giấy trên máy in và chờ tối đa **10 phút** để bạn nạp giấy rồi bấm nút tiếp tục trên máy in; sau đó tự in lại đúng trang bị ngắt (tối đa 3 lần thử) mà không in lặp các trang đã ra giấy.
- **Kẹt giấy / mở nắp:** xác nhận 2 lần liên tiếp qua `GetExtendedStatus` để tránh báo giả; khi có lỗi thật sẽ hủy lệnh hiện tại và dọn phiên CAPT an toàn (không tự in lại trang bị kẹt).
- **Đèn RGB trạng thái (GPIO48) & âm báo:**
  - Xanh đứng: sẵn sàng; xanh nháy: đang in.
  - Đỏ nháy 5 lần (150 ms) / nghỉ 2 giây lặp lại: lỗi giao thức không phục hồi được, cần tắt bật máy in hoặc rút cắm lại cáp USB. Khi USB kết nối lại, cảnh báo cũ tự được xóa.
  - Bật/tắt âm báo trên giao diện web được lưu trong `localStorage` của trình duyệt.

### Cấu hình Wi-Fi, IP tĩnh & nút BOOT
- **Thiết lập Wi-Fi không cần máy tính:** lần đầu chưa có Wi-Fi, ESP phát hotspot mở **`AirPrint-ESP-XXXX`** (không mật khẩu). Kết nối điện thoại vào hotspot này và mở `http://192.168.4.1/setup` để chọn Wi-Fi 2.4 GHz. Vẫn hỗ trợ cấu hình qua cổng COM / Improv Serial.
- **Đổi Wi-Fi & bàn giao:** mở `/setup` để đổi mạng mới (nếu lỗi kết nối sẽ giữ mạng cũ) hoặc dùng nút **Bàn giao** để xóa Wi-Fi/IP đã lưu mà vẫn giữ dữ liệu HP.
- **IP tĩnh ngay trên ESP:** mở `http://<IP-ESP>/network` để chuyển giữa DHCP và IP tĩnh (lưu trong NVS).
- **Chức năng nút BOOT (khi ESP đã khởi động xong):**
  - Bấm 1 lần: in trang kiểm tra.
  - Giữ 2 giây: hủy lệnh in đang chạy.
  - Giữ 5 giây: mở cửa sổ thiết lập / xác nhận cập nhật OTA (hiệu lực 2 phút).
  - Giữ 10 giây: khôi phục IP về DHCP (giữ nguyên Wi-Fi đã lưu).
- **Nhật ký chẩn đoán tự động:** vòng đệm 64 KB trong PSRAM (kèm 3 KB đuôi log trong RTC), xem tại `http://<IP-ESP>/diagnostics` hoặc tải file tại `http://<IP-ESP>/diagnostics.txt` trước khi rút nguồn. Không ghi mật khẩu Wi-Fi hay dữ liệu bản in vào log.

---

## Tự build và nạp firmware

### Yêu cầu môi trường
- Python 3, Node.js 24 LTS, PlatformIO Core `6.2.0` (`espressif32@6.12.0`).

### 1. Biên dịch firmware

```sh
# Canon LBP2900
pio run -e canon
python tools/package_firmware.py --env canon --out firmware/canon

# HP LaserJet P1006
pio run -e hp
python tools/package_firmware.py --env hp --out firmware/hp
```

Mặc định firmware để trống Wi-Fi (cấu hình sau khi nạp qua hotspot `AirPrint-ESP-XXXX` hoặc cổng COM). Nếu muốn cấu hình trước lúc build, sao chép `.env.example` thành `.env` và chỉnh sửa trên máy riêng. **Không chia sẻ hoặc commit `.env`, `src/local_config.h` hay firmware có chứa sẵn mật khẩu Wi-Fi.**

### 2. Nạp qua cáp USB

1. Cắm máy tính vào cổng **UART/COM** của ESP32-S3 (để cổng USB OTG trống).
2. Cài công cụ nạp nếu chưa có: `python -m pip install esptool pyserial`.
3. Chạy lệnh nạp (thay `COM5` bằng cổng thực tế):
   ```sh
   python tools/flash.py --port COM5 --build-dir firmware/canon
   ```
   > Lần đầu chuyển sang firmware này bắt buộc nạp qua cáp USB vì `project_name` là `airprint_canon` (hoặc `airprint_<profile>`).
4. Kết nối điện thoại vào Wi-Fi **`AirPrint-ESP-XXXX`**, mở `http://192.168.4.1/setup` để kết nối Wi-Fi 2.4 GHz (hoặc nhập qua Serial Monitor 115200 baud).
5. Cắm máy in vào cổng **USB OTG**, bật máy in và nhấn nút **BOOT** 1 lần để in trang kiểm tra.

### 3. Thêm máy in trên Windows qua IPP
- Đường dẫn IPP: `http://<IP-ESP>:631/ipp/print`
- Chọn **Microsoft IPP Class Driver** (không dùng driver USB CAPT/XQX gửi qua đường IPP raster). Nên đặt IP tĩnh tại `/network` nếu thêm máy in theo địa chỉ IP.

---

## Kiểm tra phần mềm

```sh
# Test trang thiết lập / mạng / OTA của ESP
node tools/test_device_pages.mjs

# Test giao diện web
cd web
npm ci
npm run check
node --test tests/*.test.ts
npm run build

# Test C native (Linux / macOS / môi trường có gcc & make)
make -C host all
ASAN_OPTIONS=detect_leaks=0 host/capt_host
python tools/test_capt_ipp.py
```

### Trạng thái kiểm chứng thực tế
- Các tối ưu mới (đệm đọc trước IPP cho Canon, đường ống nén/gửi song song 2 nhân, polling CAPT xuyên suốt band, chia lô in web và khổ nhỏ A5/A6) cần được kiểm chứng trực tiếp trên board ESP32-S3 N16R8 và máy in Canon LBP2900 thật trước khi coi là ổn định dài hạn.
- Khi thử máy thật, nên kiểm tra lần lượt: trang test bằng nút BOOT, PDF 1 trang → nhiều trang, thử cố tình hết giấy giữa chừng để kiểm tra in tiếp, và tải `/diagnostics.txt` nếu gặp lỗi.
- Chi tiết lịch sử kiểm thử và các vấn đề đang theo dõi xem tại `VALIDATION.md`, `docs/PERFORMANCE.md`, `docs/A5-A6.md` và `docs/IPP-WINDOWS-CHUNK-INVESTIGATION.md`.

---

## Giấy phép

Bản firmware kết hợp phát hành theo giấy phép **GPL-3.0-or-later** (`LICENSE`) do sử dụng driver CAPT GPL. Bản quyền MIT của dự án gốc được giữ nguyên trong `LICENSE.upstream-MIT`; thông tin mã nguồn CAPT và JBIG-KIT ghi trong `components/capt/UPSTREAM.md` và `components/xqx/UPSTREAM.md`. Dự án cộng đồng, không được Canon hay HP bảo trợ hoặc chứng nhận.
