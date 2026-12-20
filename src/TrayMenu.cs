using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using Forms = System.Windows.Forms;

namespace LkScreenshot {
 internal static class TrayMenu {
  const uint SettingsCommand=1;
  const uint ExitCommand=2;
  const uint RightButton=0x0002;
  const uint ReturnCommand=0x0100;

  public static void Show(IntPtr owner,Action settings,Action exit) {
   IntPtr menu=CreatePopupMenu();
   if(menu==IntPtr.Zero)throw new Win32Exception(Marshal.GetLastWin32Error());
   uint selected;
   try {
    if(!AppendMenu(menu,0,new UIntPtr(SettingsCommand),"Settings") ||
       !AppendMenu(menu,0,new UIntPtr(ExitCommand),"Exit"))
     throw new Win32Exception(Marshal.GetLastWin32Error());
    var point=Forms.Cursor.Position;
    SetForegroundWindow(owner);
    selected=TrackPopupMenu(menu,ReturnCommand|RightButton,point.X,point.Y,0,owner,IntPtr.Zero);
   } finally {
    DestroyMenu(menu);
    // Let Windows dismiss subsequent tray menus correctly.
    PostMessage(owner,0,IntPtr.Zero,IntPtr.Zero);
   }
   if(selected==SettingsCommand)settings();
   else if(selected==ExitCommand)exit();
  }

  [DllImport("user32.dll",SetLastError=true)] static extern IntPtr CreatePopupMenu();
  [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool AppendMenu(IntPtr menu,uint flags,UIntPtr command,string text);
  [DllImport("user32.dll")] static extern uint TrackPopupMenu(IntPtr menu,uint flags,int x,int y,int reserved,IntPtr owner,IntPtr rectangle);
  [DllImport("user32.dll")] static extern bool DestroyMenu(IntPtr menu);
  [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr window);
  [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern bool PostMessage(IntPtr window,uint message,IntPtr wParam,IntPtr lParam);
 }
}
