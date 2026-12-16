using System;
using System.Drawing;
using System.Drawing.Imaging;
class B03Maps {
    static int Clamp(double a) {return (int)Math.Max(0,Math.Min(255,Math.Round(a)));}
    static void Textile(Bitmap map, string id) {
        var rng=new Random(303);
        int n=map.Width;
        for(int y=0;y<n;y++)for(int x=0;x<n;x++){
            double u=(double)x/n, v=(double)y/n;
            double weave=7*Math.Cos(x*Math.PI/2)+6*Math.Cos(y*Math.PI/2)*((x/2)%2==0?1:-1);
            double value=181+weave+rng.Next(-15,16);
            if(id=="check"){
                bool line=Math.Abs(u+v-Math.Round((u+v)*3)/3)<.006 ||
                          Math.Abs(u-v-Math.Round((u-v)*3)/3)<.006;
                value+=(line?-110:48);
            }
            if(id=="rug"){
                double a=u*100,b=v*100;
                bool line=a<3 || b<3 || (Math.Abs(a-56)<1.5 && b<66) ||
                    (Math.Abs(b-66)<1.5 && a<76) || (Math.Abs(a-76)<1.5 && b>34) ||
                    (Math.Abs(b-34)<1.5 && a>56) || (Math.Abs(b-39)<1.5 && a<30) ||
                    (Math.Abs(a-30)<1.5 && b>39);
                value+=line?42:-15;
            }
            map.SetPixel(x,y,Color.FromArgb(Clamp(value+5),Clamp(value),Clamp(value-7)));
        }
    }
    static double Hash(int x,int y,int seed) {
        unchecked {
            uint h=(uint)(x*374761393+y*668265263+seed*1442695041);
            h=(h^(h>>13))*1274126177;
            return ((h^(h>>16))&0xffff)/65535.0;
        }
    }
    // Value noise that repeats every `cells` lattice steps, so maps tile.
    static double Noise(double u,double v,int cells,int seed) {
        double x=u*cells,y=v*cells;
        int a=(int)Math.Floor(x),b=(int)Math.Floor(y);
        double fx=x-a,fy=y-b;
        fx=fx*fx*(3-2*fx); fy=fy*fy*(3-2*fy);
        int a1=(a+1)%cells,b1=(b+1)%cells; a%=cells; b%=cells;
        double top=Hash(a,b,seed)+(Hash(a1,b,seed)-Hash(a,b,seed))*fx;
        double low=Hash(a,b1,seed)+(Hash(a1,b1,seed)-Hash(a,b1,seed))*fx;
        return top+(low-top)*fy;
    }
    static double Cloud(double u,double v,int cells,int seed) {
        return (Noise(u,v,cells,seed)+.5*Noise(u,v,cells*2,seed+1)+.25*Noise(u,v,cells*4,seed+2))/1.75;
    }
    static void Dining(Bitmap color,Graphics g,int k,int tint,string atlas) {
        int n=color.Width;
        if(k<2){
            using(var wood=new Bitmap(atlas+"/oak.png"))g.DrawImage(wood,0,0,n,n);
            if(k==0)for(int y=0;y<n;y++)for(int x=0;x<n;x++){
                double grain=(color.GetPixel(x,y).G-195)*.55;
                color.SetPixel(x,y,Color.FromArgb(Clamp(224+grain),Clamp(217+grain),Clamp(205+grain)));
            }
            return;
        }
        Color c=Color.FromArgb(tint);
        var random=new Random(520+k);
        for(int y=0;y<n;y++)for(int x=0;x<n;x++){
            double u=(double)x/n,v=(double)y/n,delta=0,warm=0;
            if(k==2)delta=16*(Cloud(u,v,4,11)-.5)+5*(Cloud(u,v,32,14)-.5);
            if(k==3)delta=8*(Cloud(u,v,6,21)-.5)+4*(random.NextDouble()-.5);
            if(k==4){
                double bend=Cloud(u,v,3,31);
                double bold=Math.Pow(1-Math.Abs(Math.Sin(Math.PI*(2*u+v)+bend*3.2+.6*Cloud(u,v,12,33))),14);
                double fine=Math.Pow(1-Math.Abs(Math.Sin(Math.PI*(3*v+2*u)+Cloud(u,v,4,37)*3.6)),30);
                delta=-78*bold*(.35+Cloud(u,v,8,41))-22*fine*Cloud(u,v,6,43)*2+7*(Cloud(u,v,5,45)-.5);
                warm=5*bold;
            }
            if(k==6)delta=5*(random.NextDouble()-.5)+6*(Noise(u,v,96,51)-.5);
            color.SetPixel(x,y,Color.FromArgb(Clamp(c.R+delta+warm),Clamp(c.G+delta),Clamp(c.B+delta-warm)));
        }
        if(k!=3)return;
        // Terrazzo chips, drawn nine times so they wrap across the tile edges.
        int[] chips={0x8E8A84,0xB7AFA3,0xF4F1EB,0xA89480,0x74716C,0xE3DACC,0xC9B8A3};
        g.SmoothingMode=System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
        for(int i=0;i<1700;i++){
            float x=(float)(random.NextDouble()*n),y=(float)(random.NextDouble()*n);
            float w=(float)(3+19*Math.Pow(random.NextDouble(),2.2)),h=w*(float)(.45+.5*random.NextDouble());
            float turn=(float)(random.NextDouble()*180);
            using(var brush=new SolidBrush(Color.FromArgb(255,Color.FromArgb(chips[random.Next(chips.Length)]))))
            for(int ox=-1;ox<2;ox++)for(int oy=-1;oy<2;oy++){
                g.ResetTransform();
                g.TranslateTransform(x+ox*n,y+oy*n);
                g.RotateTransform(turn);
                g.FillPolygon(brush,new[]{new PointF(-w/2,-h/3),new PointF(-w/6,-h/2),new PointF(w/2,-h/4),
                    new PointF(w/3,h/2),new PointF(-w/3,h/2.4f)});
            }
        }
        g.ResetTransform();
    }
    static void Main(string[] args) {
        string[] ids={"cement","oak","lacquer","screen","graphite","back"};
        int[] rgb={0,0,0xefeae1,0x181716,0x3b3b3d,0x222223};
        double[] rough={.72,.46,.38,.075,.29,.68};
        bool living=args.Length>2 && args[2]=="living";
        bool window=args.Length>2 && args[2]=="window";
        bool lighting=args.Length>2 && args[2]=="lighting";
        bool dining=args.Length>2 && args[2]=="dining";
        if(dining){
            ids=new[]{"whitewash","oak","stone","terrazzo","marble","black","leather"};
            rough=new[]{.5,.46,.42,.3,.16,.38,.56};
            rgb=new[]{0xE0D9CD,0xE3C597,0xD9D6D0,0xD0C9BD,0xF2F0EC,0x262423,0xEDE9E1};
        }
        if(lighting){
            ids=new[]{"chalk","opal","champagne","porcelain","basalt","sage","earth"};
            rough=new[]{.77,.36,.32,.41,.67,.48,.94};
            rgb=new[]{0xF1EEE6,0xFFF7E8,0xBDA481,0xEAE4D8,0x494644,0x49694B,0x45382D};
        }
        if(window){
            ids=new[]{"taupe","rail","abswhite","vent","paint"};
            rough=new[]{.84,.39,.33,.58,.77};
            rgb=new[]{0x908575,0x50483E,0xF3F2ED,0x242424,0xF0ECE2};
        }
        if(living){
            ids=new[]{"walnut","linen","check","rug","black"};
            rough=new[]{.43,.87,.86,.95,.38};
            rgb[4]=0x262423;
        }
        for(int k=0;k<ids.Length;k++){
            int n=dining?new[]{1024,1024,512,1024,1024,64,256}[k]:lighting?256:window?(k==0?512:256):living?(k==0?1024:k==4?64:512):(k<2?1024:64);
            string prefix=args[1]+"/"+ids[k];
            using(var color=new Bitmap(n,n))
            using(var normal=new Bitmap(n,n))
            using(var gloss=new Bitmap(n,n))
            using(var g=Graphics.FromImage(color)){
                if(dining)Dining(color,g,k,rgb[k],args[0]);
                else if(window || lighting){
                    Color tint=Color.FromArgb(rgb[k]);
                    var random=new Random(310+k);
                    for(int y=0;y<n;y++)for(int x=0;x<n;x++){
                        double noise=random.NextDouble()-.5;
                        double delta=noise*(k==4?7:3);
                        if(lighting){
                            if(k==2)delta=4*noise+6*Math.Cos(y*Math.PI/2);
                            if(k==3 && random.Next(140)==0)delta-=random.Next(20,70);
                            if(k==4)delta=noise*19+3*Math.Sin(x*Math.PI/16+y*Math.PI/32);
                            if(k==5)delta=10*noise+6*Math.Cos(x*Math.PI/16);
                            if(k==6)delta=62*noise;
                        }else if(k==0)delta=26*noise+12*Math.Cos(x*Math.PI/2)+
                            9*Math.Cos(y*Math.PI/2)*((x/2)%2==0?1:-1)+4*Math.Sin(y*Math.PI/8);
                        color.SetPixel(x,y,Color.FromArgb(Clamp(tint.R+delta),Clamp(tint.G+delta),Clamp(tint.B+delta)));
                    }
                }else if(living && k==0){
                    using(var wood=new Bitmap(args[0]+"/oak.png"))g.DrawImage(wood,0,0,n,n);
                    for(int y=0;y<n;y++)for(int x=0;x<n;x++){
                        var c=color.GetPixel(x,y);
                        double grain=(c.G-195)*1.3+6*Math.Sin(y*.12+Math.Sin(x*.013));
                        color.SetPixel(x,y,Color.FromArgb(Clamp(169+grain),Clamp(120+grain),Clamp(84+grain)));
                    }
                }else if(living && k<4)Textile(color,ids[k]);
                else if(k<2){
                    using(var source=new Bitmap(args[0]+"/"+ids[k]+".png"))
                        g.DrawImage(source,0,0,n,n);
                }else g.Clear(Color.FromArgb(255,Color.FromArgb(rgb[k])));
                var lum=new double[n,n];
                for(int y=0;y<n;y++)for(int x=0;x<n;x++) lum[x,y]=color.GetPixel(x,y).G;
                for(int y=0;y<n;y++)for(int x=0;x<n;x++){
                    double dx=lum[(x+n-1)%n,y]-lum[(x+1)%n,y];
                    double dy=lum[x,(y+n-1)%n]-lum[x,(y+1)%n];
                    double length=Math.Sqrt(dx*dx+dy*dy+16384);
                    normal.SetPixel(x,y,Color.FromArgb(Clamp(128+127*dx/length),Clamp(128+127*dy/length),Clamp(128+127*128/length)));
                    int r=(lighting||window||dining)?Clamp(255*rough[k]+.38*(Color.FromArgb(rgb[k]).G-lum[x,y])):Clamp(255*rough[k]+(living?(k==0?120:k==4?36:180)-lum[x,y]:k<2?((k==0?215:195)-lum[x,y])*.5:0)* (living?.25:1));
                    gloss.SetPixel(x,y,Color.FromArgb(r,r,r));
                }
                color.Save(prefix+"_Color.png",ImageFormat.Png);
                normal.Save(prefix+"_Normal.png",ImageFormat.Png);
                gloss.Save(prefix+"_Roughness.png",ImageFormat.Png);
            }
        }
    }
}
