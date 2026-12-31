#!/usr/bin/env python3
"""Package a built PlatformIO firmware env into a flashable & Git-OTA folder.

Outputs bootloader.bin, partitions.bin, ota_data_initial.bin, firmware.bin,
manifest.json, version.json (used by ESP32 GitHub OTA), and SHA256SUMS.
"""
import argparse, hashlib, json, shutil, struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROFILE_NAMES = {
    'hp': 'HP LaserJet P1102 / P1006 ESP 32',
    'hp_p1008': 'HP LaserJet P1008 TEST ESP 32',
    'canon': 'Canon LBP CAPT ESP 32',
    'pixma': 'Canon PIXMA USB ESP 32',
    'standard': 'USB Printer PCL5 PS Brother ESP 32',
    'thermal': 'Thermal TSPL ESC-POS ESP 32',
}
DEFAULT_MODELS = {
    'canon': 'lbp2900',
    'hp': 'p1006',
    'hp_p1008': 'p1008',
    'pixma': 'pixma',
    'standard': 'generic',
    'thermal': 'tspl-escpos',
    'all': 'universal',
}
DEFAULT_BRANDS = {
    'canon': 'canon',
    'pixma': 'canon',
    'hp': 'hp',
    'hp_p1008': 'hp',
    'standard': 'standard',
    'thermal': 'thermal',
    'all': 'all',
}


RELEASE_NOTES = {"31/12/2026": {
    "hp": "hp | Tự nhận lại máy in sau khi tắt và bật nguồn. Kiểm tra USB sau 3 giây rồi mỗi 2 giây, khởi động lại cổng trống mỗi 30 giây khi vẫn mất kết nối. Tạm dừng khi in, quét hoặc OTA. Xử lý Smart Install trên P1102/P1102w sau 20 giây.",
    "hp_p1008": "hp_p1008 | Tự nhận lại máy in sau khi tắt và bật nguồn. Kiểm tra USB sau 3 giây rồi mỗi 2 giây, khởi động lại cổng trống mỗi 30 giây khi vẫn mất kết nối. Tạm dừng khi in, quét hoặc OTA.",
    "canon": "canon | Tự nhận lại máy in sau khi tắt và bật nguồn. Kiểm tra USB sau 3 giây rồi mỗi 2 giây, khởi động lại cổng trống mỗi 30 giây khi vẫn mất kết nối. Tạm dừng khi in, quét hoặc OTA.",
    "pixma": "pixma | Tự nhận lại máy in sau khi tắt và bật nguồn. Kiểm tra USB sau 3 giây rồi mỗi 2 giây, khởi động lại cổng trống mỗi 30 giây khi vẫn mất kết nối. Tạm dừng khi in, quét hoặc OTA.",
    "standard": "standard | Tự nhận lại máy in sau khi tắt và bật nguồn. Kiểm tra USB sau 3 giây rồi mỗi 2 giây, khởi động lại cổng trống mỗi 30 giây khi vẫn mất kết nối. Tạm dừng khi in, quét hoặc OTA.",
    "thermal": "thermal | Tự nhận lại máy in sau khi tắt và bật nguồn. Kiểm tra USB sau 3 giây rồi mỗi 2 giây, khởi động lại cổng trống mỗi 30 giây khi vẫn mất kết nối. Tạm dừng khi in, quét hoặc OTA."
},
"29/12/2026.1": {
    "hp": "HP LaserJet · Wi-Fi Mesh: ưu tiên điểm phát cùng tên có sóng mạnh khi kết nối lại. Xem BSSID, kênh và RSSI, bật/tắt tự chuyển hoặc tìm thủ công trong mục Wi-Fi. Chuyển điểm phát có thể ngắt mạng trong giây lát.",
    "hp_p1008": "HP P1008 · Wi-Fi Mesh: ưu tiên điểm phát cùng tên có sóng mạnh khi kết nối lại. Xem BSSID, kênh và RSSI, bật/tắt tự chuyển hoặc tìm thủ công trong mục Wi-Fi. Chuyển điểm phát có thể ngắt mạng trong giây lát.",
    "canon": "Canon CAPT · Wi-Fi Mesh: ưu tiên điểm phát cùng tên có sóng mạnh khi kết nối lại. Xem BSSID, kênh và RSSI, bật/tắt tự chuyển hoặc tìm thủ công trong mục Wi-Fi. Chuyển điểm phát có thể ngắt mạng trong giây lát.",
    "pixma": "Canon PIXMA · Wi-Fi Mesh: ưu tiên điểm phát cùng tên có sóng mạnh khi kết nối lại. Xem BSSID, kênh và RSSI, bật/tắt tự chuyển hoặc tìm thủ công trong mục Wi-Fi. Chuyển điểm phát có thể ngắt mạng trong giây lát.",
    "standard": "Standard · Wi-Fi Mesh: ưu tiên điểm phát cùng tên có sóng mạnh khi kết nối lại. Xem BSSID, kênh và RSSI, bật/tắt tự chuyển hoặc tìm thủ công trong mục Wi-Fi. Chuyển điểm phát có thể ngắt mạng trong giây lát.",
    "thermal": "Thermal · Wi-Fi Mesh: ưu tiên điểm phát cùng tên có sóng mạnh khi kết nối lại. Xem BSSID, kênh và RSSI, bật/tắt tự chuyển hoặc tìm thủ công trong mục Wi-Fi. Chuyển điểm phát có thể ngắt mạng trong giây lát."
},
"29/12/2026": {
    "hp": "HP P1102/P1102w: hỏi trạng thái trước khi in và mỗi 60 giây khi rảnh. Thử phục hồi cổng USB trống và chờ kết nối lại tối đa 30 giây khi nhận lệnh. Cần thử thực tế. Tăng stack web_reboot lên 6 KB và sửa trạng thái hỗ trợ khi mất USB.",
    "hp_p1008": "HP P1008 chuyên biệt. Tăng stack web_reboot lên 6 KB và sửa trạng thái hỗ trợ khi mất USB.",
    "canon": "Canon LBP CAPT. Tăng stack web_reboot lên 6 KB và sửa trạng thái hỗ trợ khi mất USB.",
    "standard": "Standard, Brother, Epson và PCL. Tăng stack web_reboot lên 6 KB và sửa trạng thái hỗ trợ khi mất USB.",
    "thermal": "Máy in tem và hóa đơn. Tăng stack web_reboot lên 6 KB và sửa trạng thái hỗ trợ khi mất USB.",
    "pixma": "Canon PIXMA. Tăng stack web_reboot lên 6 KB và sửa trạng thái hỗ trợ khi mất USB."
},
"28/12/2026": {
    "hp": "Thêm tiếng Trung giản thể (中文) và lưu lựa chọn ngôn ngữ trong trình duyệt. Bản HP hỗ trợ sửa lỗi XQX khi Windows gửi RAW 9100 tới M1005 (03f0:3b17). Cần thử trên máy thật.",
    "hp_p1008": "Thêm tiếng Trung giản thể (中文) và lưu lựa chọn ngôn ngữ trong trình duyệt. Bản thử nghiệm dành riêng cho HP LaserJet P1008. Máy M1005 dùng bản hp.",
    "canon": "Thêm tiếng Trung giản thể (中文) và lưu lựa chọn ngôn ngữ trong trình duyệt. Bản CAPT dành cho Canon LBP2900 và các máy LBP tương thích.",
    "pixma": "Thêm tiếng Trung giản thể (中文) và lưu lựa chọn ngôn ngữ trong trình duyệt. Bản Canon PIXMA hỗ trợ in và quét trên các mẫu tương thích. G1000 và G1010 vẫn đang thử nghiệm.",
    "standard": "Thêm tiếng Trung giản thể (中文) và lưu lựa chọn ngôn ngữ trong trình duyệt. Bản văn phòng gồm Brother brlaser, Epson L3210 đen trắng, Epson LQ, HP P2035 và các driver phổ thông.",
    "thermal": "Thêm tiếng Trung giản thể (中文) và lưu lựa chọn ngôn ngữ trong trình duyệt. Bản máy in tem và hóa đơn dùng TSPL, ZPL, EPL2, CPCL, EZPL, Brother QL hoặc ESC/POS."
},
"23/12/2026": {
    "standard": "Epson L3210 dùng ESC/P Raster đen trắng thay cho driver máy in kim LQ. HP LaserJet P2035 dùng PCL5 ở 300 hoặc 600 dpi. Cả hai cần thử trên máy thật. Máy chỉ khai báo PCL3GUI sẽ không tự chọn PCL3.",
    "hp": "Thêm HP LaserJet P2035 qua USB 03f0:5d17 hoặc tên máy, dùng PCL5 ở 300 hoặc 600 dpi. Không cần tệp .dl cho P2035. Khả năng in trên firmware máy in 20081120 chưa được xác nhận.",
    "hp_p1008": "Bản thử nghiệm riêng cho HP LaserJet P1008 dùng XQX. Nếu dùng P2035, hãy chọn bản HP tổng hợp hoặc Standard. Bản này không bổ sung driver mới.",
    "canon": "Bản Canon CAPT dành cho LBP2900 và các mẫu LBP tương thích. Giữ nguyên danh sách driver CAPT. Bản cập nhật này chưa được thử trên máy in thật.",
    "pixma": "Bản Canon PIXMA dùng BJL và BJRaster3. Giữ nguyên danh sách driver PIXMA. Các mẫu G1000 và G1010 vẫn đang thử nghiệm.",
    "thermal": "Bản cho máy in tem và hóa đơn dùng TSPL, ZPL, EPL2, CPCL, EZPL, Brother QL hoặc ESC/POS. Giữ nguyên danh sách driver máy in nhiệt."
}}


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--env', default='esp32s3')
    p.add_argument('--model', default='')
    p.add_argument('--notes', default='')
    p.add_argument('--out', default='')
    args = p.parse_args()

    model = args.model or DEFAULT_MODELS.get(args.env, args.env)
    brand = DEFAULT_BRANDS.get(args.env, args.env)
    BUILD = ROOT / '.pio/build' / args.env
    OUT = Path(args.out) if args.out else (ROOT / 'firmware' / brand / model)
    OUT.mkdir(parents=True, exist_ok=True)

    names = ['bootloader.bin', 'partitions.bin', 'firmware.bin']
    for name in names:
        shutil.copyfile(BUILD / name, OUT / name)

    app = (OUT / 'firmware.bin').read_bytes()
    if args.env in PROFILE_NAMES:
        # IDF app descriptor follows the first image and segment headers.
        expected = ('airprint_' + args.env).encode()
        project = app[80:112].split(b'\0', 1)[0]
        if len(app) < 288 or struct.unpack_from('<I', app, 32)[0] != 0xabcd5432 or project != expected:
            raise SystemExit('Wrong OTA application identity: refusing model package')

    # Reset OTA selection on USB flashing so a previous ota_1 cannot boot instead.
    shutil.copyfile(BUILD / 'ota_data_initial.bin', OUT / 'ota_data_initial.bin')
    names.append('ota_data_initial.bin')

    # Match and verify ota_0 in the binary partition table, rather than guess offsets.
    app_offset = None
    table = (OUT / 'partitions.bin').read_bytes()
    for pos in range(0, len(table) - 31, 32):
        magic, kind, sub, offset, size, label, flags = struct.unpack('<HBBII16sI', table[pos:pos + 32])
        if magic != 0x50aa:
            continue
        if kind == 0 and sub == 0x10:
            app_offset = offset
    if app_offset != 0x20000:
        raise SystemExit(f'Unexpected ota_0 offset: {app_offset}')

    settings = json.loads((BUILD / 'flasher_args.json').read_text())['flash_settings']
    version = app[48:80].split(b'\0', 1)[0].decode('ascii')
    fw_sha256 = hashlib.sha256(app).hexdigest()
    display_name = PROFILE_NAMES.get(args.env, 'AirPrint ESP')

    manifest = {
        'chip': 'esp32s3',
        'board': 'ESP32-S3 N16R8',
        'version': version,
        'physical_printer_tested': False,
        'flash_size': settings['flash_size'],
        'flash_mode': settings['flash_mode'],
        'flash_freq': settings['flash_freq'],
        'profile': args.env,
        'model': model,
        'name': display_name,
        'files': {
            '0x0': 'bootloader.bin',
            '0x8000': 'partitions.bin',
            '0xf000': 'ota_data_initial.bin',
            hex(app_offset): 'firmware.bin',
        },
    }
    (OUT / 'manifest.json').write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')

    version_info = {
        'profile': args.env,
        'model': model,
        'name': display_name,
        'version': version,
        'file': 'firmware.bin',
        'size': len(app),
        'sha256': fw_sha256,
        'notes': args.notes or f"{version} — " + RELEASE_NOTES.get(version, {}).get(args.env, display_name),
    }
    (OUT / 'version.json').write_text(json.dumps(version_info, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')

    for name in ['LICENSE', 'LICENSE.upstream-MIT', 'README.md']:
        if (ROOT / name).exists():
            shutil.copyfile(ROOT / name, OUT / name)
    if (ROOT / 'README.md').exists():
        readme = (ROOT / 'README.md').read_text(encoding='utf-8')
        for link in ('firmware/', 'docs/'):
            readme = readme.replace('](' + link, '](../../../' + link)
        intro = (f"# {display_name} — {version}\n\n"
                 f"**Profile** `{args.env}` · **Model** `{model}`\n\n"
                 f"{version_info['notes']}\n\n"
                 "Để cập nhật OTA, dùng [firmware.bin](firmware.bin) của đúng profile đang chạy. "
                 "Khi nạp qua USB, dùng bốn tệp và địa chỉ trong [manifest.json](manifest.json). "
                 "Đối chiếu [SHA256SUMS](SHA256SUMS) trước khi nạp.\n\n---\n\n")
        (OUT / 'README.md').write_text(intro + readme, encoding='utf-8')
    # Keep all three language links local to the downloadable profile.
    for filename in ('README.en.md', 'README.zh-CN.md'):
        source = ROOT / filename
        if not source.exists():
            continue
        text = source.read_text(encoding='utf-8')
        for link in ('firmware/', 'docs/'):
            text = text.replace('](' + link, '](../../../' + link)
        label = '固件配置' if filename == 'README.zh-CN.md' else 'Firmware profile'
        heading = (f"**{label}** `{args.env}` · {display_name} · {version}\n\n"
                   "[firmware.bin](firmware.bin) · [manifest.json](manifest.json) · "
                   "[SHA256SUMS](SHA256SUMS)\n\n")
        (OUT / filename).write_text(heading + text, encoding='utf-8')
    for stale in ['VALIDATION.md', 'BUILD_STATUS.md']:
        p_stale = OUT / stale
        if p_stale.exists():
            p_stale.unlink()

    checksum_files = names + ['manifest.json', 'version.json']
    (OUT / 'SHA256SUMS').write_text(
        ''.join(hashlib.sha256((OUT / n).read_bytes()).hexdigest() + '  ' + n + '\n' for n in checksum_files),
        encoding='utf-8',
    )

    # Also update ESP Web Tools manifest for the GitHub Pages 1-click Web Flasher (docs/manifests/<env>.json).
    if args.env in PROFILE_NAMES:
        raw_base = f'https://raw.githubusercontent.com/marion001/ESP32s3_N16R8-AirPrint/main/firmware/{brand}/{model}'
        ewt_dir = ROOT / 'docs' / 'manifests'
        ewt_dir.mkdir(parents=True, exist_ok=True)
        ewt_manifest = {
            'name': f'AirPrint ESP — {display_name}',
            'version': version,
            'new_install_prompt_erase': False,
            'builds': [
                {
                    'chipFamily': 'ESP32-S3',
                    'parts': [
                        {'path': f'{raw_base}/bootloader.bin', 'offset': 0},
                        {'path': f'{raw_base}/partitions.bin', 'offset': 32768},
                        {'path': f'{raw_base}/ota_data_initial.bin', 'offset': 61440},
                        {'path': f'{raw_base}/firmware.bin', 'offset': app_offset},
                    ],
                }
            ],
        }
        (ewt_dir / f'{args.env}.json').write_text(
            json.dumps(ewt_manifest, indent=2, ensure_ascii=False) + '\n',
            encoding='utf-8',
        )

    print('Packaged firmware:', OUT)
    print('OTA version.json:', OUT / 'version.json', f'(version={version}, size={len(app)})')


if __name__ == '__main__':
    main()
