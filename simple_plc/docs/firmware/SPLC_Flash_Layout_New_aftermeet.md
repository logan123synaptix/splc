Phân chia lại flash
- Sau cuộc họp đã thống nhất, hiện tại không cần RuleB (0x0803C000-0x0803DFFF), Payload (0x08038000-0x08039FFF)(backup nữa), nếu lỗi user họ tự nạp lại
- DATA_BASE vẫn là 0x08040000 (cuối Flash)
- Layout lại flash:
+ Rule(chỉ chứa những thứ liên quan đến Rule): 0x0803E000-0x0803FFFF
+ Payload (chứa payload của khối MQTT&HTTP): 0x0803C000-0x0803DFFF
+ Retain (Chứa các tag retain, vẫn chia nhỏ thành các page và lưu lần lượt như cũ): 0x0803A000-0x0803BFFF
+ Retain backup (Thay vì như trước, khi sector retain đầy, nó sẽ lưu vào RAM rồi lưu lại vào flash, hiện tại khi đầy sẽ lưu vào sector này đồng thời xóa sector retain, rồi khi retain backup đầy thì sẽ lại làm tương tự với retain): 0x08038000 - 0x08039FFF
+ Kho chứng chỉ mqtt-cert vẫn dùng 1 sector: 0x08036000 - 0x08037FFF
+ Config (Chứa tất cả các config:từ cổng 485 (role, baudrate, .....), mqtt (broker, host, device_id, username,...), wifi (ssid, pass,...), http, ....) nói chung tất cả những thứ liên quan đến config (tôi chấp nhận mỗi lần đổi 1 config là cần deploy lại rule): 0x08034000 - 0x08035FFF

-> Còn thừa 1 sector từ cái wifi cũ thì sẽ giành cho firmware -> size được mở rộng lên 208KB

- Update mới nữa là: Hiện tổng mqtt và http chúng ta sẽ có là 16 khối (tối đa), gọi số khối mqtt là x, số khối http là y. Nếu user dùng x khối mqtt thì sẽ chỉ được dùng y=16-x khối http và ngược lại. 

-Chỗ hiện tại mà chúng ta cần tập trung là tìm ra phương pháp mà lưu payload để phù hợp với phương pháp mqtt trên. Chúng ta sẽ lên kế hoạch, tìm ra phương pháp sau đó rồi viết tài liệu. Chứ hiện tại chúng ta sẽ không code gì cả