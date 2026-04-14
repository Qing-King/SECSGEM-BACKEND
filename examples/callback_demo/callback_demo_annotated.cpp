// callback_demo_annotated.cpp
//
// 这是 callback_demo.cpp 的“中文详注阅读版”。
// 目的不是替代原文件，而是帮助 C++ 初学者理解：
// 1. using / std::function 是什么
// 2. set_on_connected(...) 为什么只是“注册”，不是“立刻执行”
// 3. connect() 成功后，为什么会自动跑到回调里
// 4. lambda、[this]、std::move、const 引用、范围 for 等常见语法
//
// 这个文件被包在 #if 0 中，默认不会参与编译。
// 这样即使它和原始示例拥有同名类、同名函数，也不会产生重复定义问题。

#if 0

// 头文件（#include）相当于“把某些功能声明引进来”。
// 这些都是 C++ 标准库头文件。

// <cstdint> 提供固定宽度整数类型，比如 std::uint8_t。
// uint8_t 可以理解成“8 位无符号整数”，范围是 0~255。
#include <cstdint>

// <functional> 提供 std::function。
// std::function 可以装“任何符合某种函数签名的可调用对象”。
#include <functional>

// <iostream> 提供 std::cout / std::cerr / std::endl，
// 用于在控制台打印文本。
#include <iostream>

// <string> 提供 std::string，表示字符串。
#include <string>

// <utility> 提供 std::move。
// std::move 常见用途之一是：把一个对象的内容“移动”给另一个对象。
#include <utility>

// <vector> 提供 std::vector。
// vector 可以理解成“可变长度数组”。
#include <vector>

// namespace 的作用是“给名字分组”，避免和别的代码重名。
// 这里表示：下面的 MiniConnection / MiniHostService / print_usage
// 都放在 demo 这个命名空间里。
namespace demo {

// 这是一个最小化的“连接类”。
// 它模拟了真实项目里的 HsmsConnection，但功能非常少：
// - 可以注册 3 种回调
// - 可以模拟 connect 成功/失败
// - 可以模拟 close
// - 可以模拟“收到一包数据”
class MiniConnection {
public:
    // using 可以理解成“给一个很长的类型名字起别名”。
    //
    // std::function<void()> 的意思是：
    // “一个不接收参数、也没有返回值的函数类型”
    //
    // ConnectedHandler 这个别名就表示：
    // “连接成功时要调用的回调函数类型”
    using ConnectedHandler = std::function<void()>;

    // 断开连接时要调用的回调函数类型。
    // 它和 ConnectedHandler 的函数签名一样，都是 void()。
    using DisconnectedHandler = std::function<void()>;

    // PacketHandler 的意思是：
    // “一个接收 const std::vector<std::uint8_t>& 参数，
    //   并且没有返回值的函数类型”
    //
    // const std::vector<std::uint8_t>& 可以拆开理解：
    // - std::vector<std::uint8_t>：一个字节数组
    // - &：引用，表示不拷贝，直接用原对象
    // - const：只读，不允许在函数里修改这个数组
    using PacketHandler = std::function<void(const std::vector<std::uint8_t>&)>;

    // 这个函数不是“执行连接成功逻辑”，而是“保存连接成功回调”。
    //
    // 形参 handler 的类型是 ConnectedHandler，也就是上面定义的
    // std::function<void()>。
    //
    // 所以外部可以传进来：
    // - 普通函数
    // - lambda
    // - 其他可调用对象
    void set_on_connected(ConnectedHandler handler) {
        std::cout << "[MiniConnection] set_on_connected(): storing callback" << std::endl;

        // std::move(handler) 的作用：
        // 把形参 handler 里的内容移动到成员变量 on_connected_ 里。
        //
        // 这里你可以先简单记成：
        // “把这个回调保存起来，后面再用”
        on_connected_ = std::move(handler);
    }

    // 保存“断开连接时的回调”。
    void set_on_disconnected(DisconnectedHandler handler) {
        std::cout << "[MiniConnection] set_on_disconnected(): storing callback" << std::endl;
        on_disconnected_ = std::move(handler);
    }

    // 保存“收到数据包时的回调”。
    void set_on_packet_received(PacketHandler handler) {
        std::cout << "[MiniConnection] set_on_packet_received(): storing callback" << std::endl;
        on_packet_received_ = std::move(handler);
    }

    // 这个 connect() 不是真连网络，而是“模拟连接”。
    //
    // 参数 simulate_success：
    // - true  表示这次连接模拟成功
    // - false 表示这次连接模拟失败
    //
    // 返回值 bool：
    // - true  表示连接成功
    // - false 表示连接失败
    bool connect(bool simulate_success) {
        std::cout << "[MiniConnection] connect(): start" << std::endl;

        // 如果传进来的是 false，就模拟连接失败。
        // !simulate_success 中的 ! 表示“取反”。
        if (!simulate_success) {
            std::cout << "[MiniConnection] connect(): simulated TCP connect failed" << std::endl;
            return false;
        }

        // 走到这里表示连接成功。
        connected_ = true;
        std::cout << "[MiniConnection] connect(): simulated TCP connect succeeded" << std::endl;

        // 这里非常关键：
        // 我们先把之前保存下来的 on_connected_ 拷贝到局部变量 handler。
        //
        // 你可以先把它理解成：
        // “把通讯录里的电话号码拿出来，准备拨打”
        ConnectedHandler handler = on_connected_;

        // std::function 可以像布尔值一样判断：
        // - 如果里面真的装了一个函数对象，那么 if (handler) 为 true
        // - 如果里面是空的，那么 if (handler) 为 false
        if (handler) {
            std::cout << "[MiniConnection] connect(): invoking stored on_connected callback now" << std::endl;

            // 这里是真正调用回调的地方。
            //
            // 也就是说：
            // set_on_connected(...) 只是“登记”
            // handler() 才是“执行”
            handler();
        } else {
            std::cout << "[MiniConnection] connect(): no on_connected callback registered" << std::endl;
        }

        return true;
    }

    // 模拟关闭连接。
    void close() {
        // 如果本来就没连着，就直接返回。
        if (!connected_) {
            std::cout << "[MiniConnection] close(): already disconnected" << std::endl;
            return;
        }

        connected_ = false;
        std::cout << "[MiniConnection] close(): simulated socket closed" << std::endl;

        // 取出已保存的断开回调。
        DisconnectedHandler handler = on_disconnected_;
        if (handler) {
            std::cout << "[MiniConnection] close(): invoking stored on_disconnected callback now" << std::endl;
            handler();
        }
    }

    // 模拟“收到一包字节数据”。
    //
    // 参数 bytes 是一个 const 引用：
    // - 不会拷贝整个数组
    // - 函数内部不会修改它
    void simulate_packet(const std::vector<std::uint8_t>& bytes) {
        std::cout << "[MiniConnection] simulate_packet(): packet arrived, size=" << bytes.size() << std::endl;

        PacketHandler handler = on_packet_received_;
        if (handler) {
            std::cout << "[MiniConnection] simulate_packet(): invoking stored packet callback now" << std::endl;
            handler(bytes);
        } else {
            std::cout << "[MiniConnection] simulate_packet(): no packet callback registered" << std::endl;
        }
    }

private:
    // private 表示这些成员只能在类内部使用，外部不能直接访问。

    // 这三个成员变量就是“保存回调的地方”。
    // 后面的 {} 表示默认初始化为空。
    ConnectedHandler on_connected_{};
    DisconnectedHandler on_disconnected_{};
    PacketHandler on_packet_received_{};

    // 当前是否处于“已连接”状态。
    bool connected_{false};
};

// 这个类用来模拟上层业务对象。
// 它的角色类似真实项目里的 HostService：
// - 自己不直接处理底层连接细节
// - 而是把回调注册给 MiniConnection
// - 然后在回调里写“连接成功后我要做什么”
class MiniHostService {
public:
    // init() 在这个例子里的作用，就是把所有回调注册好。
    void init() {
        std::cout << "[MiniHostService] init(): wiring callbacks" << std::endl;
        wire_callbacks();
    }

    // 外部调用 MiniHostService::connect()，
    // 它再把事情转交给 connection_.connect()。
    bool connect(bool simulate_success) {
        std::cout << "[MiniHostService] connect(): calling connection_.connect(...)" << std::endl;

        // const bool ok 的意思是：
        // - 定义一个 bool 变量 ok
        // - const 表示初始化后不能再修改
        const bool ok = connection_.connect(simulate_success);

        // 三目运算符：
        // (ok ? "true" : "false")
        // 如果 ok 为 true，就取 "true"；否则取 "false"
        std::cout << "[MiniHostService] connect(): return value = " << (ok ? "true" : "false") << std::endl;
        return ok;
    }

    // 对外暴露关闭连接。
    void close() {
        connection_.close();
    }

    // 对外暴露模拟收到数据。
    void simulate_packet(const std::vector<std::uint8_t>& bytes) {
        connection_.simulate_packet(bytes);
    }

private:
    // private 函数，只能在类内部调用。
    void wire_callbacks() {
        // 这里注册“连接成功回调”。
        //
        // [this]() { ... } 是一个 lambda 表达式。
        // 你可以先把 lambda 理解成“现场写的匿名小函数”。
        //
        // [this] 的意思是：
        // “把当前对象指针 this 捕获进来”
        //
        // 这样 lambda 内部才能访问当前对象的成员，比如：
        // - state_
        // - select()
        // - connection_
        connection_.set_on_connected([this]() {
            std::cout << "[MiniHostService] on_connected callback: entered" << std::endl;
            std::cout << "[MiniHostService] on_connected callback: this logic was only registered earlier" << std::endl;
            std::cout << "[MiniHostService] on_connected callback: it runs now because MiniConnection::connect() called handler()" << std::endl;

            // 连接建立后，先把状态设成“已连接但未选择”。
            state_ = "CONNECTED_NOT_SELECTED";
            std::cout << "[MiniHostService] on_connected callback: state -> " << state_ << std::endl;

            // 然后继续执行后续逻辑。
            // 在真实项目里，这里相当于“连接成功后自动做下一步”。
            select();
        });

        // 注册断开回调。
        connection_.set_on_disconnected([this]() {
            std::cout << "[MiniHostService] on_disconnected callback: entered" << std::endl;
            state_ = "DISCONNECTED";
            std::cout << "[MiniHostService] on_disconnected callback: state -> " << state_ << std::endl;
        });

        // 注册“收到数据包时”的回调。
        //
        // 这里的 lambda 没有写 [this]，而是写成 []。
        // 这表示：这个 lambda 不捕获外部任何变量。
        //
        // 参数写成：
        // (const std::vector<std::uint8_t>& bytes)
        // 表示收到的数据包会以只读引用方式传进来。
        connection_.set_on_packet_received([](const std::vector<std::uint8_t>& bytes) {
            std::cout << "[MiniHostService] on_packet_received callback: got bytes =";

            // 范围 for（range-based for）语法：
            // for (类型 变量 : 容器)
            //
            // 这里表示：把 bytes 里的每一个字节，依次取出来放到变量 b 中。
            for (std::uint8_t b : bytes) {
                // static_cast<int>(b) 是“显式类型转换”。
                // 因为 uint8_t 常常会被当成字符处理，
                // 转成 int 后打印更直观。
                std::cout << ' ' << static_cast<int>(b);
            }
            std::cout << std::endl;
        });
    }

    // 这个 select() 只是一个模拟动作。
    // 用来说明：回调内部不只是打印日志，还可以继续调用别的成员函数。
    void select() {
        std::cout << "[MiniHostService] select(): called from inside on_connected callback" << std::endl;
        state_ = "SELECTED";
        std::cout << "[MiniHostService] select(): state -> " << state_ << std::endl;
    }

    // 成员对象：
    // MiniHostService 拥有一个 MiniConnection。
    //
    // 写成 MiniConnection connection_{};
    // 表示定义一个名为 connection_ 的成员对象，并默认初始化。
    MiniConnection connection_{};

    // 保存当前状态。
    //
    // {"DISCONNECTED"} 表示：
    // 初始值就是字符串 "DISCONNECTED"。
    std::string state_{"DISCONNECTED"};
};

// 这是一个普通函数，用来打印程序帮助信息。
void print_usage() {
    std::cout << "Usage:\n"
              << "  callback_demo_minimal.exe\n"
              << "  callback_demo_minimal.exe --fail\n";
}

}  // namespace demo

// main() 是 C++ 程序入口。
//
// argc 表示命令行参数个数
// argv 表示命令行参数数组
//
// 例如运行：
//   callback_demo_minimal.exe --fail
// 那么 argv[0] 通常是程序名，argv[1] 是 --fail
int main(int argc, char* argv[]) {
    // 默认让这次“模拟连接”成功。
    bool simulate_success = true;

    // 解析命令行参数。
    //
    // for (int i = 1; i < argc; ++i)
    // 表示从第 1 个参数开始遍历。
    // 不从 0 开始是因为 argv[0] 通常是程序自身名字。
    for (int i = 1; i < argc; ++i) {
        // 把当前参数转成 std::string，方便和 "--fail" 这种文本比较。
        const std::string arg = argv[i];

        if (arg == "--fail") {
            simulate_success = false;
        } else if (arg == "--help" || arg == "-h") {
            demo::print_usage();
            return 0;
        } else {
            std::cerr << "unknown argument: " << arg << std::endl;
            demo::print_usage();
            return 1;
        }
    }

    std::cout << "==== callback demo start ====" << std::endl;

    // 创建一个 MiniHostService 对象。
    demo::MiniHostService host;

    // 先初始化，把回调注册好。
    host.init();

    std::cout << "\n---- step 1: call host.connect() ----" << std::endl;

    // 调用 connect()，看看后面是否会自动进入 on_connected 回调。
    const bool ok = host.connect(simulate_success);

    // 如果连接失败，那么 on_connected 回调体就不会执行。
    if (!ok) {
        std::cout << "\n[main] connect failed, so the on_connected callback body never ran." << std::endl;
        std::cout << "==== callback demo end ====" << std::endl;
        return 0;
    }

    // 如果连接成功，就继续模拟收到一个数据包。
    std::cout << "\n---- step 2: simulate one packet ----" << std::endl;

    // 这里的 {1, 2, 3, 4} 是初始化列表语法。
    // 它会临时构造出一个 std::vector<std::uint8_t>。
    host.simulate_packet({1, 2, 3, 4});

    // 最后模拟断开连接。
    std::cout << "\n---- step 3: close connection ----" << std::endl;
    host.close();

    std::cout << "==== callback demo end ====" << std::endl;
    return 0;
}

#endif
