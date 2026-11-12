# Mô phỏng giao thông Cellular Automaton

Ứng dụng C++17 mô phỏng giao thông tại một nút giao bốn hướng trên lưới cellular automaton 2D. Giao diện dùng Qt Widgets; lõi mô phỏng cũng có chương trình dòng lệnh, bộ benchmark CSV và bộ kiểm thử.

## Mô hình

- Lưới vuông mặc định **500 x 500 ô**, được lưu thành ma trận 2D. Có bốn làn một ô chạy thẳng theo trục Bắc–Nam và Đông–Tây; xe đi qua vùng giao nhau rồi rời lưới ở cạnh đối diện. Phiên bản này chưa mô phỏng rẽ, đổi làn hoặc người đi bộ.
- Xe tuân theo NaSch: tăng tốc tối đa một ô mỗi bước đến `vmax` (mặc định 5), giới hạn tốc độ theo khoảng trống phía trước, sau đó giảm tốc ngẫu nhiên với xác suất `p` (mặc định 0,1). Ô lưới là đơn vị khoảng cách; một bước mô phỏng là một lần cập nhật đồng bộ.
- Đèn có hai pha cố định, không xung đột: Bắc/Nam xanh rồi Đông/Tây xanh. Thời lượng từng pha cấu hình được; chưa có pha vàng. Xe đang trong vùng giao nhau được phép thoát khỏi vùng này khi pha đổi; luồng vuông góc chờ vùng giao nhau trống trước khi đi vào.
- `arrival_rate` là xác suất sinh xe ở đầu làn mỗi bước khi ô đó trống; `initial_density` là xác suất ban đầu có xe trên các ô làn ngoài vùng giao nhau.
- Hạt giống tạo trạng thái và giảm tốc ngẫu nhiên có tính xác định. Cập nhật tuần tự và OpenMP cho cùng kết quả.
- `average_waiting_time` là số bước dừng trung bình của các xe đã rời lưới; `average_queue_length` là số xe đứng yên trung bình sau mỗi bước.

## Yêu cầu

- Windows 10/11.
- Visual Studio Community với workload **Desktop development with C++** (MSVC).
- CMake 3.21 trở lên; OpenMP đi kèm MSVC.
- Qt 6.2 trở lên, cài riêng qua Qt Online Installer, chọn Qt Widgets và bộ kit MSVC khớp với Visual Studio.
- Python 3 chỉ cần để chạy script benchmark; `matplotlib` chỉ cần để vẽ biểu đồ.

Không tải mã nguồn hoặc dependency bên ngoài tự động. Nếu Qt chưa được cài hoặc CMake chưa tìm thấy Qt, cấu hình sẽ dừng và hướng dẫn đặt đường dẫn kit Qt.

## Build và chạy nhanh

1. Cài Visual Studio, CMake và Qt theo mục Yêu cầu.
2. Mở **Developer PowerShell for VS** tại thư mục dự án, đặt `QT_DIR` tới kit MSVC đã cài rồi build:

   ```powershell
   $env:QT_DIR = "C:\Qt\6.12.0\msvc2022_64"
   .\build_windows.bat
   ```

   Sửa số phiên bản/kit cho khớp máy của bạn. Script cấu hình CMake, build Release và chạy CTest; nếu Qt chưa có, cài Qt trước.
3. Chạy `run_gui.bat`. CMake tự triển khai Qt runtime và plugin cạnh file thực thi sau khi build. Có thể sao chép thư mục `build\Release` cùng thư mục `build\config` để đóng gói bản chạy portable.

Nếu muốn cấu hình/build thủ công:

```powershell
cmake -S . -B build -DCMAKE_PREFIX_PATH="C:\Qt\6.12.0\msvc2022_64"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\traffic_ca_gui.exe
```

Trong Visual Studio, dùng **File → Open → Folder...** để mở thư mục có `CMakeLists.txt`. Chọn target `traffic_ca_gui` làm startup item, sau đó nhấn **Ctrl+F5** để chạy.

## Sử dụng

Trong GUI, chọn kịch bản và chỉnh kích thước lưới (mỗi cạnh 50–500 ô, mặc định 500), số bước, mật độ và xác suất xe đến, seed, `vmax`, xác suất giảm tốc NaSch, thời lượng hai pha đèn và chế độ OpenMP. Các nút **Chạy**, **Tạm dừng**, **Bước tiếp** và **Đặt lại** điều khiển mô phỏng. Khi sửa tham số, lần chạy/bước kế tiếp sẽ khởi tạo lại mô phỏng theo cấu hình đang hiển thị.

CLI dùng kịch bản đầu tiên trong `config\scenarios.json` nếu không chỉ định file:

```powershell
.\build\Release\traffic_ca.exe --steps 2000 --seed 123 --grid-size 500 --arrival-rate 0.3 --max-speed 5 --slowdown 0.1 --parallel
.\build\Release\traffic_ca.exe --scenario .\config\scenarios.json
```

`traffic_ca --help` liệt kê các tham số. Kết quả in số xe đã rời lưới, thời gian chờ trung bình, hàng chờ trung bình, xe còn lại và state hash.

## Benchmark

```powershell
.\scripts\run_benchmark.ps1
python .\scripts\plot.py .\results\benchmark.csv
```

Runner đo chế độ tuần tự và OpenMP, lặp nhiều lần rồi ghi `results\benchmark.csv`. Có thể truyền `-BuildDirectory`, `-OutputPath`, `-Steps` và `-Repetitions`. Cài matplotlib tùy chọn bằng `python -m pip install matplotlib`.

## Cấu trúc

- `src/`: cấu hình, lưới 2D, RNG xác định, mô hình đèn, engine, metrics, CLI, GUI và benchmark.
- `config/scenarios.json`: kịch bản mẫu dùng chung cho GUI và CLI.
- `tests/test_all.cpp`: kiểm thử cấu hình, lưới 2D, pha đèn, tín hiệu, tái lập theo seed và tương đương OpenMP.
- `scripts/`: benchmark runner PowerShell và script vẽ CSV tùy chọn.
- `build_windows.bat`, `run_gui.bat`: build và mở GUI trên Windows.
