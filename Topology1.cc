#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/netanim-module.h"
#include "ns3/mobility-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("ComplexTopologyExample");

// 記錄數據的函數
static void CwndChange (Ptr<OutputStreamWrapper> stream, uint32_t oldCwnd, uint32_t newCwnd)
{
  *stream->GetStream () << Simulator::Now ().GetSeconds () << "\t" << newCwnd << std::endl;
}

void ConnectTrace (Ptr<OutputStreamWrapper> stream)
{
  Config::ConnectWithoutContext (
    "/NodeList/0/$ns3::TcpL4Protocol/SocketList/0/CongestionWindow", 
    MakeBoundCallback (&CwndChange, stream)
  );
}

int main (int argc, char *argv[])
{
  // 選項 1: 使用 TCP Cubic (預設)
  //std::string socketType = "ns3::TcpCubic"; 
  //std::string filename = "topology_cubic.dat";

  // 選項 2: 使用 TCP NewReno (要跑 Reno 時，請解除下面兩行註解，並註解掉上面兩行)
  std::string socketType = "ns3::TcpNewReno";
  std::string filename = "topology_reno.dat";

  // ============================================================

  // 設定 TCP 協議
  Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue (socketType));
  Config::SetDefault ("ns3::TcpSocket::SegmentSize", UintegerValue (1000));
  Config::SetDefault ("ns3::TcpSocket::InitialCwnd", UintegerValue (1));

  // 1. 建立 15 個節點 (n0 ~ n14)
  NodeContainer nodes;
  nodes.Create (15);

  // 安裝物理模型，告訴 ns-3 這些節點是"定住不動"的
  MobilityHelper mobility;
  mobility.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
  mobility.Install (nodes);

  // 2. 設定鏈路屬性 (模擬真實網路，中間有延遲)
  PointToPointHelper p2p;
  p2p.SetDeviceAttribute ("DataRate", StringValue ("10Mbps"));
  p2p.SetChannelAttribute ("Delay", StringValue ("2ms")); // 每跳 2ms，來回就要很久
  p2p.SetQueue ("ns3::DropTailQueue", "MaxSize", StringValue ("10000B")); // 限制緩衝區大小以觸發擁塞

  // 3. 依照圖片連接拓樸
  InternetStackHelper stack;
  stack.Install (nodes);
  
  NetDeviceContainer devices;
  Ipv4AddressHelper address;
  Ipv4InterfaceContainer interfaces;
  
  // 為了方便，我們用一個 Lambda 函數來快速連接並分配 IP
  int subnet = 1;
  auto Connect = [&](int a, int b) {
      NetDeviceContainer d = p2p.Install(nodes.Get(a), nodes.Get(b));
      std::ostringstream subnetStream;
      subnetStream << "10.1." << subnet++ << ".0";
      address.SetBase(subnetStream.str().c_str(), "255.255.255.0");
      Ipv4InterfaceContainer i = address.Assign(d);
      return i; // 回傳介面以便之後使用
  };

  // --- 建構左邊 (Senders) ---
  Connect(0, 2); // n0 - n2
  Connect(1, 2); // n1 - n2

  // --- 建構中間骨幹 (Backbone) ---
  Connect(2, 3); // n2 - n3
  Connect(3, 5); // n3 - n5
  Connect(5, 7); // n5 - n7
  Connect(7, 9); // n7 - n9 (到這裡進 Gateway)

  // --- 建構中間分支 (Interference) ---
  Connect(3, 4); // n3 - n4
  Connect(5, 6); // n5 - n6
  Connect(7, 8); // n7 - n8

  // --- 建構右邊 (Receivers) ---
  // 我們需要記錄 n9 到 n14 的介面，因為 n14 是接收端
  Connect(9, 10);
  Connect(9, 11);
  Connect(9, 12);
  Connect(9, 13);
  Ipv4InterfaceContainer n9n14 = Connect(9, 14); // n9 - n14 (目標)

  // 4. 建立路由表 (這步很重要！不然封包不知道怎麼跳過這麼多節點)
  Ipv4GlobalRoutingHelper::PopulateRoutingTables ();

  // 5. 設定應用程式 (從最左邊 n0 傳到最右邊 n14)
  
  // 接收端 (Sink) 在 n14
  uint16_t port = 8080;
  PacketSinkHelper sink ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), port));
  ApplicationContainer sinkApp = sink.Install (nodes.Get (14));
  sinkApp.Start (Seconds (0.0));
  sinkApp.Stop (Seconds (20.0));

  // 發送端 (Source) 在 n0
  BulkSendHelper source ("ns3::TcpSocketFactory", InetSocketAddress (n9n14.GetAddress (1), port));
  source.SetAttribute ("MaxBytes", UintegerValue (0));
  ApplicationContainer sourceApp = source.Install (nodes.Get (0));
  sourceApp.Start (Seconds (1.0));
  sourceApp.Stop (Seconds (20.0));

  // 6. 追蹤數據 (Trace Cwnd)
  AsciiTraceHelper ascii;
  Ptr<OutputStreamWrapper> stream = ascii.CreateFileStream (filename);
  
  // 安排在 1.1 秒的時候 (應用程式啟動後) 執行連接動作
  Simulator::Schedule (Seconds (1.1), &ConnectTrace, stream);

  Simulator::Stop (Seconds (20.0));
  AnimationInterface anim ("animation.xml");

  // --- 左邊發送區 ---
    anim.SetConstantPosition(nodes.Get(0), 0, 0);   // n0 (左上)
    anim.SetConstantPosition(nodes.Get(1), 0, 20);  // n1 (左下)
    anim.SetConstantPosition(nodes.Get(2), 10, 10); // n2 (匯聚點)

    // --- 中間骨幹 (一直線) ---
    anim.SetConstantPosition(nodes.Get(3), 20, 10); // n3
    anim.SetConstantPosition(nodes.Get(5), 30, 10); // n5
    anim.SetConstantPosition(nodes.Get(7), 40, 10); // n7
    anim.SetConstantPosition(nodes.Get(9), 50, 10); // n9 (右邊樞紐)

    // --- 中間干擾分支 (掛在骨幹上下) ---
    anim.SetConstantPosition(nodes.Get(4), 20, 20); // n4 (掛在 n3 下面)
    anim.SetConstantPosition(nodes.Get(6), 30, 0);  // n6 (掛在 n5 上面)
    anim.SetConstantPosition(nodes.Get(8), 40, 20); // n8 (掛在 n7 下面)

    // --- 右邊接收區 (扇形展開) ---
    anim.SetConstantPosition(nodes.Get(10), 60, 0);   // n10
    anim.SetConstantPosition(nodes.Get(11), 60, 5);   // n11
    anim.SetConstantPosition(nodes.Get(12), 60, 10);  // n12 (中間)
    anim.SetConstantPosition(nodes.Get(13), 60, 15);  // n13
    anim.SetConstantPosition(nodes.Get(14), 60, 20);  // n14
  Simulator::Run ();
  Simulator::Destroy ();

  return 0;
}