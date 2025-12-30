#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/config-store-module.h"
#include "ns3/tcp-header.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("RenoCwndTraceExample");

// 輸出 Cwnd 變化
static void CwndChange (Ptr<OutputStreamWrapper> stream, uint32_t oldCwnd, uint32_t newCwnd)
{
  *stream->GetStream () << Simulator::Now ().GetSeconds () << "\t" << newCwnd << std::endl;
}

// 連接 Trace
static void TraceCwnd (Ptr<Socket> socket, Ptr<OutputStreamWrapper> stream)
{
  socket->TraceConnectWithoutContext ("CongestionWindow", MakeBoundCallback (&CwndChange, stream));
}

int main (int argc, char *argv[])
{
  // 【修改 1】設定 RENO 作為預設的 TCP 擁塞控制演算法
  Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue ("ns3::TcpNewReno"));

  double simulationTime = 20.0; 

  NodeContainer nodes;
  nodes.Create (2);

  PointToPointHelper pointToPoint;
  pointToPoint.SetDeviceAttribute ("DataRate", StringValue ("10Mbps"));
  pointToPoint.SetChannelAttribute ("Delay", StringValue ("10ms"));

  NetDeviceContainer devices;
  devices = pointToPoint.Install (nodes);

  InternetStackHelper stack;
  stack.Install (nodes);

  Ipv4AddressHelper address;
  address.SetBase ("10.1.1.0", "255.255.255.0");
  Ipv4InterfaceContainer interfaces = address.Assign (devices);

  // Client (接收端)
  uint16_t sinkPort = 8080;
  Address sinkAddress (InetSocketAddress (interfaces.GetAddress (1), sinkPort));
  PacketSinkHelper packetSinkHelper ("ns3::TcpSocketFactory", sinkAddress);
  ApplicationContainer sinkApp = packetSinkHelper.Install (nodes.Get (1));
  sinkApp.Start (Seconds (0.0));
  sinkApp.Stop (Seconds (simulationTime));

  // Server (傳輸端)
  BulkSendHelper bulkSendHelper ("ns3::TcpSocketFactory", sinkAddress);
  bulkSendHelper.SetAttribute ("MaxBytes", UintegerValue (0));
  ApplicationContainer sourceApp = bulkSendHelper.Install (nodes.Get (0));
  sourceApp.Start (Seconds (1.0));
  sourceApp.Stop (Seconds (simulationTime));

  // 【修改 2】輸出檔名改為 reno_cwnd_trace.dat
  AsciiTraceHelper ascii;
  Ptr<OutputStreamWrapper> stream = ascii.CreateFileStream ("reno_cwnd_trace.dat");

  auto connectTrace = [&sourceApp, stream]() {
      Ptr<Application> app = sourceApp.Get (0); 
      Ptr<BulkSendApplication> bulkSendApp = DynamicCast<BulkSendApplication> (app);
      
      if (bulkSendApp)
      {
          Ptr<Socket> tcpSocket = bulkSendApp->GetSocket (); 
          if (tcpSocket)
          {
              TraceCwnd (tcpSocket, stream);
              NS_LOG_UNCOND ("Reno Cwnd Trace Connected Successfully."); 
          }
      }
  };

  Simulator::Schedule (Seconds (1.000000001), connectTrace);
  
  Simulator::Stop (Seconds (simulationTime));
  Simulator::Run ();
  Simulator::Destroy ();
  
  return 0;
}