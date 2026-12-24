#include "paint.h"
#include <fstream>
#include <cassert>
using namespace Gdiplus;
#pragma pack(push,2)
struct Entry {
    BYTE w,h,colors=0,reserved=0;
    WORD planes=1,bpp=32;
    DWORD length,offset;
};
#pragma pack(pop)
int main() {
    ULONG_PTR token=0;
    GdiplusStartupInput startup;
    if(GdiplusStartup(&token,&startup,nullptr)!=Ok)return 1;
    std::ofstream out("build/Kedu.ico",std::ios::binary);
    if(!out)return 2;
    constexpr WORD sizes[]={16,20,24,32,40,48,64,96,128,256};
    const WORD header[]={0,1,WORD(std::size(sizes))};
    out.write((char*)header,sizeof(header));
    DWORD pos=DWORD(sizeof(header)+sizeof(Entry)*std::size(sizes));
    for(auto n:sizes) {
        DWORD length=DWORD(sizeof(BITMAPINFOHEADER)+n*n*4+((n+31)/32)*4*n);
        Entry e{BYTE(n),BYTE(n),0,0,1,32,length,pos};
        out.write((char*)&e,sizeof(e));
        pos+=length;
    }
    for(auto n:sizes) {
        Bitmap b(n,n,PixelFormat32bppARGB);
        { Graphics g(&b);g.Clear(Color(0,0,0,0));kedu::drawIcon(g,n); }
        BITMAPINFOHEADER info={};
        info.biSize=sizeof(info);info.biWidth=n;info.biHeight=n*2;
        info.biPlanes=1;info.biBitCount=32;info.biSizeImage=n*n*4;
        out.write((char*)&info,sizeof(info));
        BitmapData data{};Rect r(0,0,n,n);
        if(b.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&data)!=Ok)return 3;
        for(int i=n-1;i>=0;--i)out.write((char*)data.Scan0+i*data.Stride,n*4);
        b.UnlockBits(&data);
        std::string mask(((n+31)/32)*4*n,0);
        out.write(mask.data(),mask.size());
    }
    GdiplusShutdown(token);
    return out?0:4;
}
