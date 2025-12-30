#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"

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
  // 選項 1: 使用 TCP Cubic 
  //std::string socketType = "ns3::TcpCubic"; 
  //std::string filename = "high_delay_cubic.dat";

  // 選項 2: 使用 TCP NewReno 
  std::string socketType = "ns3::TcpNewReno";
  std::string filename = "high_delay_reno.dat";

  // ============================================================

  // 設定 TCP 協議
  Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue (socketType));
  Config::SetDefault ("ns3::TcpSocket::SegmentSize", UintegerValue (1000));
  Config::SetDefault ("ns3::TcpSocket::InitialCwnd", UintegerValue (1));
  // 設定 TCP Socket 發送與接收緩衝區為 2MB (2 * 1024 * 1024)
  Config::SetDefault ("ns3::TcpSocket::SndBufSize", UintegerValue (2097152));
  Config::SetDefault ("ns3::TcpSocket::RcvBufSize", UintegerValue (2097152));

  // 1. 建立 15 個節點 (n0 ~ n14)
  NodeContainer nodes;
  nodes.Create (15);

  // 2. 設定鏈路屬性 (模擬真實網路，中間有延遲)
  PointToPointHelper p2p;
  p2p.SetDeviceAttribute ("DataRate", StringValue ("10Mbps"));
  p2p.SetChannelAttribute ("Delay", StringValue ("20ms")); // 每跳 2ms，來回就要很久
  p2p.SetQueue ("ns3::DropTailQueue", "MaxSize", StringValue ("10000B")); // 限制緩衝區大小以觸發擁塞

  // 3. 依照圖片連接拓樸
  InternetStackHelper stack;

  // 【設定流量控制層】
  // 強制設定流量控制層的佇列也很小 (10000 Bytes)
  TrafficControlHelper tch;
  tch.SetRootQueueDisc ("ns3::FifoQueueDisc", "MaxSize", StringValue ("10000B"));
  
  // --- [修正 1] 刪除了 stack.SetTrafficControlHelper(tch); ---
  // 直接安裝 Stack 到節點上
  stack.Install (nodes);
  
  NetDeviceContainer devices;
  Ipv4AddressHelper address;
  Ipv4InterfaceContainer interfaces;
  
  // 為了方便，我們用一個 Lambda 函數來快速連接並分配 IP
  int subnet = 1;
  auto Connect = [&](int a, int b) {
      NetDeviceContainer d = p2p.Install(nodes.Get(a), nodes.Get(b));
      
      // --- [修正 2] 在建立裝置時，一併安裝流量控制層 ---
      tch.Install(d); 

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
  Simulator::Run ();
  Simulator::Destroy ();

  return 0;
}