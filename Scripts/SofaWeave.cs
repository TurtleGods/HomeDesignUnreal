using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

// 256 yarns per 64 cm tile. Alternate warp and weft in a seeded basket weave.
class SofaWeave {
    const int N=2048;
    static byte Byte(double x) { return (byte)Math.Max(0,Math.Min(255,Math.Round(x))); }
    static void Save(byte[] pixels,string path) {
        using(var b=new Bitmap(N,N,PixelFormat.Format24bppRgb)){
            var d=b.LockBits(new Rectangle(0,0,N,N),ImageLockMode.WriteOnly,b.PixelFormat);
            Marshal.Copy(pixels,0,d.Scan0,pixels.Length);
            b.UnlockBits(d);
            b.Save(path,ImageFormat.Png);
        }
    }
    static void Main(string[] args) {
        var rand=new Random(784);
        var yarn=new double[512];
        for(int i=0;i<512;i++)yarn[i]=rand.Next(-4,5);
        var slub=new double[256*256];
        for(int i=0;i<slub.Length;i++)slub[i]=rand.Next(-16,17);
        var h=new float[N*N];
        var buf=new byte[N*N*3];
        for(int y=0;y<N;y++)for(int x=0;x<N;x++){
            int i=y*N+x, a=x/8,b=y/8;
            bool warp=((a+b)&1)==0;
            double u=((warp?x:y)%8-3.5)/4, v=((warp?y:x)%8-3.5)/4;
            double crown=Math.Sqrt(1-u*u)*(1-.48*v*v);
            double hair=rand.NextDouble()-.5;
            double fleck=rand.Next(95)==0?rand.Next(-50,45):0;
            h[i]=(float)(crown+.14*hair);
            double local=.6*slub[a+b*256]+.4*slub[(a/4)+(b/3)*256];
            double l=130+55*crown+local+yarn[warp?a:b+256]+hair*42+fleck+4*Math.Cos(9*u+v*2);
            buf[i*3]=Byte(l+3);buf[i*3+1]=Byte(l);buf[i*3+2]=Byte(l+1);
        }
        Save(buf,args[0]+"_Color.png");
        for(int i=0;i<h.Length;i++){
            int x=i%N;
            double dx=h[x==0?i+N-1:i-1]-h[x==N-1?i-N+1:i+1];
            double dy=h[(i+N*N-N)%h.Length]-h[(i+N)%h.Length];
            double f=127/Math.Sqrt(1+dx*dx+dy*dy);
            buf[i*3]=Byte(128+f);buf[i*3+1]=Byte(128+f*dy);buf[i*3+2]=Byte(128+f*dx);
        }
        Save(buf,args[0]+"_Normal.png");
        for(int i=0;i<h.Length;i++)buf[i*3]=buf[i*3+1]=buf[i*3+2]=Byte(239-39*h[i]);
        Save(buf,args[0]+"_Roughness.png");
    }
}
