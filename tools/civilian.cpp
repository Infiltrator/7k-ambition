// SPDX-License-Identifier: GPL-2.0-or-later
// Offline orthographic character renderer. See tools/README for regeneration.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <future>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Byte = uint8_t;
using Bytes = std::vector<Byte>;
using Ramp = std::array<Byte, 6>;
constexpr double pi = 3.141592653589793;

// Shade ramps in PAL_STD. The two team ramps are remapped by the game.
constexpr Ramp flax   {0x53,0x67,0x6c,0x79,0x7c,0x7f};
constexpr Ramp linen  {0x93,0x58,0x5a,0x5c,0x5e,0x5f};
constexpr Ramp indigo {0x41,0x43,0x45,0x47,0x49,0x4b};
constexpr Ramp teal   {0x11,0x15,0x17,0x19,0x1b,0x1d};
constexpr Ramp wool   {0x71,0x62,0x64,0x67,0x69,0x6c};
constexpr Ramp russet {0x73,0x74,0x75,0x76,0x77,0x78};
constexpr Ramp hide   {0x70,0x72,0x73,0x50,0x75,0x77};
constexpr Ramp black  {0x90,0x91,0x92,0x93,0x94,0x96};
constexpr Ramp gold   {0xbb,0xba,0xb9,0x83,0x81,0x7c};
constexpr Ramp iron   {0x91,0x93,0x96,0x99,0x9c,0x9f};
constexpr Ramp skin1  {0x54,0x76,0x78,0x79,0x7b,0x7d};
constexpr Ramp skin2  {0x73,0x75,0x77,0x78,0x79,0x7b};
constexpr Ramp skin3  {0x71,0x73,0x50,0x75,0x76,0x78};
constexpr Ramp team   {0xe3,0xe3,0xe2,0xe1,0xe0,0xe0};
constexpr Ramp trim   {0xe7,0xe7,0xe6,0xe5,0xe4,0xe4};

struct Vec {
    double x, y, z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(double k) const { return {x*k,y*k,z*k}; }
};
Vec cross(Vec a, Vec b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
double dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec unit(Vec v) { return v*(1/std::sqrt(dot(v,v))); }
Vec mix(Vec a, Vec b, double k) { return a+(b-a)*k; }
constexpr Vec up{0,0,1}, front{0,1,0}, side{1,0,0};

// Intersect two equal-length bones, bending towards pole.
Vec joint(Vec a, Vec b, double length, Vec pole) {
    Vec axis = unit(b-a);
    double h = std::sqrt(std::max(0., length*length-dot(b-a,b-a)/4));
    return mix(a,b,.5) + unit(pole-axis*dot(axis,pole))*h;
}

struct Sample {
    float depth = -1000;
    float light = 0;
    const Ramp* material = nullptr;
};

// Resolve cloth and skin in RGB before reducing to PAL_STD. Never mix a
// nation's remappable pixels into another fabric or a reserved palette entry.
struct Palette {
    Vec rgb[256];
    Byte nearest[32*32*32];

    Palette() {
        std::ifstream file("data/RESOURCE/PAL_STD.RES", std::ios::binary);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.seekg(8);
        for (auto& p : rgb) p={double(file.get()),double(file.get()),double(file.get())};
        for (int i=0; i<32768; ++i) {
            Vec target{double((i>>10)*8+4),double((i>>5 & 31)*8+4),double((i&31)*8+4)};
            double best=1e9;
            for (int k=1;k<224;++k) {
                Vec diff=target-rgb[k];
                double cost=dot(diff,diff)+.42*diff.y*diff.y;
                if (cost<best) { best=cost; nearest[i]=Byte(k); }
            }
        }
    }
    Byte index(Vec p) const {
        auto q=[](double v) { return std::clamp(int(v/8),0,31); };
        return nearest[(q(p.x)<<10)+(q(p.y)<<5)+q(p.z)];
    }
};
const Palette palette;

// Camera looking down onto the ground plane. Positions in the depth buffers
// are in supersampled pixels; model coordinates are in joint-space units.
// The diagonal views expose both the top of the shoulders and the face.
constexpr double cameraAngle=44*pi/180;
const double elevation=std::sin(cameraAngle), vertical=std::cos(cameraAngle);
constexpr int size=160, scale=4, pitch=size*scale, centre=size/2;
struct Renderer {
    std::vector<Sample> image = std::vector<Sample>(pitch*pitch);
    std::vector<float> shadow = std::vector<float>(pitch*pitch);
    const double yaw, zoom;
    const int ground;
    double fall=0;
    // Scale the head and hair together about the neck for map-size views.
    Vec headCentre{};
    bool drawingHead=false;
    Renderer(int direction, double scaleFactor, int baseline)
        : yaw((direction-1)*pi/4), zoom(scaleFactor), ground(baseline) {}

    Vec project(Vec p) const {
        if (drawingHead) p=mix(headCentre,p,.86);
        double x = (p.x*std::cos(yaw)+p.y*std::sin(yaw))*zoom;
        double y = (p.y*std::cos(yaw)-p.x*std::sin(yaw))*zoom;
        double z = std::max(0.,p.z)*zoom;
        return {(centre+x)*scale, (centre+elevation*y-vertical*z)*scale,
                (vertical*y+elevation*z)*scale};
    }

    // Directional shadow map in ground coordinates. The same projection
    // shades folds under sleeves and headgear, and casts the figure's shadow.
    static Vec lightView(Vec p) {
        double y=p.y-centre*scale;
        double h=elevation*p.z-vertical*y;
        return {p.x+.004*h, centre*scale+elevation*(elevation*y+vertical*p.z-.408*h), h};
    }
    template<bool lightPass>
    void raster(Vec a, Vec b, Vec c, const Ramp& material, double shade) {
        Vec u=b-a,v=c-a;
        double det=u.x*v.y-u.y*v.x;
        if (std::abs(det)<1e-6) return;
        int l=int(std::min({a.x,b.x,c.x})), r=int(std::max({a.x,b.x,c.x}));
        int t=int(std::min({a.y,b.y,c.y})), d=int(std::max({a.y,b.y,c.y}));
        if (l<0 || t<0 || r>=pitch || d>=pitch) throw std::runtime_error("pose outside canvas");
        for (int y=t;y<=d;++y) for (int x=l;x<=r;++x) {
            double dx=x+.5-a.x, dy=y+.5-a.y;
            double s=(dx*v.y-dy*v.x)/det, q=(dy*u.x-dx*u.y)/det;
            if (s<0 || q<0 || s+q>1) continue;
            float z=float(a.z+s*u.z+q*v.z);
            auto i=y*pitch+x;
            if constexpr (lightPass) shadow[i]=std::max(shadow[i],z);
            else if (z>image[i].depth) image[i]={z,float(shade),&material};
        }
    }

    void triangle(Vec a, Vec b, Vec c, const Ramp& material) {
        raster<true>(lightView(a),lightView(b),lightView(c),material,0);
        Vec n=cross(b-a,c-a);
        if (n.z<1e-6) return;
        n=unit(n);
        double light=.255+.65*dot(n,{.48,-.59,.65});
        double glint=std::max(0.,dot(n,{.215,-.34,.915}));
        bool hard=&material==&gold || &material==&iron;
        light+=(hard ? .58 : .19)*std::pow(glint,hard ? 28 : 12);
        raster<false>(a,b,c,material,light);
    }

    // Keep the original twelve directions and subdivide each arc eight ways.
    static constexpr int sides=12*8;
    using Ring=std::array<Vec,sides>;
    Ring ring(Vec centre, Vec x, Vec y, double folds=0) const {
        static const Ring circle=[] {
            Ring points{};
            for (int i=0;i<sides;++i) {
                double angle=2*pi*i/sides;
                // A shared fold pattern keeps pleats aligned across cloth bands.
                double pleat=std::sin(9*angle)+.38*std::sin(14*angle+.4);
                points[i]={std::cos(angle),std::sin(angle),pleat};
            }
            return points;
        }();
        Ring points;
        for (int i=0;i<sides;++i) {
            Vec radial=x*circle[i].x+y*circle[i].y;
            points[i]=project(centre+radial*(1+folds*circle[i].z));
        }
        return points;
    }

    void band(const Ring& a, const Ring& b, const Ramp& material) {
        for (int i=0;i<sides;++i) {
            int j=(i+1)%sides;
            triangle(a[i],b[j],b[i],material);
            triangle(a[i],a[j],b[j],material);
        }
    }
    void cap(Vec centre, const Ring& rim, bool top, const Ramp& material) {
        Vec c=project(centre);
        for (int i=0;i<sides;++i) {
            int j=(i+1)%sides;
            if (top) triangle(c,rim[i],rim[j],material);
            else triangle(c,rim[j],rim[i],material);
        }
    }

    // Tapered elliptical sections form garments and limbs around the rig.
    void tube(Vec a, Vec b, double ax, double ay, double bx, double by,
              const Ramp& material) {
        Vec axis=unit(b-a);
        Vec x=unit(cross(std::abs(axis.y)<.95 ? front : up,axis));
        Vec y=cross(axis,x);
        Ring lower=ring(a,x*ax,y*ay), upper=ring(b,x*bx,y*by);
        band(lower,upper,material);
        cap(a,lower,false,material);
        cap(b,upper,true,material);
    }
    void rod(Vec a, Vec b, double r, const Ramp& material) {
        tube(a,b,r,r,r,r,material);
    }
    void oval(Vec p, double x, double y, double z, const Ramp& m) {
        // Interpolate the original four cross sections. Limit the tangents
        // at the two inner rings so the radius never overshoots the profile.
        constexpr double height[]={-1,-.55,.46,1};
        constexpr double radius[]={.29,.86,.91,.33};
        constexpr int steps=20;
        auto slope=[&](int i) {
            return (radius[i+1]-radius[i])/(height[i+1]-height[i]);
        };
        const double tangent[]={slope(0),2*slope(0)*slope(1)/(slope(0)+slope(1)),
                                0,slope(2)};
        auto section=[&](double h, double r) {
            return ring(p+up*(z*h),side*(x*r),front*(y*r));
        };
        Ring last=section(height[0],radius[0]);
        cap(p-up*z,last,false,m);
        for (int i=0;i<3;++i) {
            double span=height[i+1]-height[i];
            for (int j=1;j<=steps;++j) {
                double u=double(j)/steps, v=1-u;
                double r=v*v*((1+2*u)*radius[i]+u*span*tangent[i])
                        +u*u*((1+2*v)*radius[i+1]-v*span*tangent[i+1]);
                Ring next=section(height[i]+u*span,r);
                band(last,next,m);
                last=next;
            }
        }
        cap(p+up*z,last,true,m);
    }

    Byte resolve(int x, int y) const {
        int count=0, cast=0, dyed=0;
        Vec colour{};
        double dyeLight=0;
        for (int j=y*scale;j<(y+1)*scale;++j) for (int k=x*scale;k<(x+1)*scale;++k) {
            int i=j*pitch+k;
            if (shadow[i]>0) ++cast;
            const auto& sample=image[i];
            if (!sample.material) continue;
            ++count;
            auto uv=lightView({k+.5,j+.5,sample.depth});
            double lit=sample.light;
            // Warm reflected light on the face beneath headwear.
            if (sample.material==&skin1 || sample.material==&skin2 || sample.material==&skin3)
                lit+=.075;
            if (int(uv.x)>0 && int(uv.x)<pitch-1 && int(uv.y)>0 && int(uv.y)<pitch-1) {
                int h=int(uv.y)*pitch+int(uv.x);
                for (int d : {0,1,-1,pitch,-pitch})
                    if (shadow[h+d]>uv.z+scale*.86) lit-=.036;
            }
            // Contact darkening at overlaps, without outlining lit contours.
            for (int d : {-pitch,pitch,-1,1}) {
                const auto& beside=image[i+d*scale];
                if (!beside.material) lit-=.093;
                else if (beside.depth>sample.depth+scale*1.35) lit-=.106;
            }
            lit=std::clamp(lit,.0,1.);
            const auto& ramp=*sample.material;
            if (&ramp==&team || &ramp==&trim) {
                ++dyed;
                dyeLight+=lit-(&ramp==&trim ? .12:0);
            } else {
                int lo=std::min(4,int(lit*5));
                colour=colour+mix(palette.rgb[ramp[lo]],palette.rgb[ramp[lo+1]],lit*5-lo);
            }
        }
        if (count<scale*scale*.46) return cast>=scale*scale*.66 ? 0 : 255;
        if (dyed*2>=count) {
            constexpr Byte levels[]={0xe7,0xe6,0xe3,0xe2,0xe1,0xe0};
            return levels[std::clamp(int(dyeLight*6/dyed),0,5)];
        }
        return palette.index(colour*(1./(count-dyed)));
    }

    Bytes bitmap() const {
        Bytes pixels(size*size,255);
        int left=size, right=0, top=size, bottom=0;
        for (int y=1;y<size-1;++y) for (int x=1;x<size-1;++x)
            pixels[y*size+x]=resolve(x,y);
        // Selection outline, including where the outline overlaps a shadow.
        for (int y=1;y<size-1;++y) for (int x=1;x<size-1;++x) {
            int i=y*size+x;
            if (pixels[i]==0 || pixels[i]==255) {
                for (int delta : {-size,size,-1,1,-size-1,-size+1,size-1,size+1}) {
                    if (pixels[i+delta]>0 && pixels[i+delta]<0xf2)
                        pixels[i]=pixels[i]==0 || pixels[i]==0xf3 ? 0xf3 : 0xf2;
                }
            }
            if (pixels[i]!=255) {
                left=std::min(left,x); right=std::max(right,x);
                top=std::min(top,y); bottom=std::max(bottom,y);
            }
        }
        // Centre horizontal bounds so the engine can mirror around the tile centre.
        left=std::min(left,size-1-right);
        right=size-1-left;
        Bytes out{Byte(16+left-centre),Byte(ground+top-centre),
                  Byte(right-left+1),0,Byte(bottom-top+1),0};
        int skip=0;
        auto flush=[&] {
            if (skip>7) { out.push_back(0xf8); out.push_back(Byte(skip)); }
            else if (skip) out.push_back(Byte(256-skip));
            skip=0;
        };
        for (int y=top;y<=bottom;++y) for (int x=left;x<=right;++x) {
            Byte colour=pixels[y*size+x];
            if (colour==255) { if (++skip==255) flush(); }
            else { flush(); out.push_back(colour); }
        }
        flush();
        if (out.size()%2) out.push_back(0);
        return out;
    }
};

struct Costume {
    std::string code;
    const Ramp &skin, &hair, &coat, &legs;
    double skirt, sleeve;
    int strikes;
    bool bow;
    // Match the scale and ground line of the race's original movement frames.
    double zoom;
    int ground;
};
const Costume costumes[] = {
    {"CH",skin1,black, linen, indigo, 6, .75,6,true,1.24,27},
    {"NO",skin1,russet,flax,  wool,   7, .90,5,true,1.24,27},
    {"MA",skin2,black, flax,  skin2,  5, .00,5,false,1.33,31},
    {"GR",skin1,hide,  linen, skin1,  9, .14,5,false,1.33,31},
    {"VI",skin1,gold,  wool,  hide,   6,1.00,5,false,1.45,32},
    {"PE",skin2,black, teal,  flax,  10, .95,5,true,1.44,27},
    {"JA",skin1,black, indigo,wool,   7, .72,5,false,1.38,30},
    {"EG",skin2,black, skin2, skin2,  8, .00,6,true,1.27,29},
    {"IN",skin2,black, skin2, flax,   6, .00,6,false,1.45,32},
    {"ZU",skin3,black, skin3, skin3,  6, .00,7,false,1.39,29},
};

struct Model : Renderer {
    const Costume& suit;
    const std::string& race;
    const Ramp &skin, &hair, &coat;
    Vec hip;
    double lean=0, twist=0;

    Model(const Costume& c, int direction)
        : Renderer(direction,c.zoom,c.ground), suit(c), race(c.code),
          skin(c.skin), hair(c.hair), coat(c.coat) {}

    // Local frame above the pelvis. Counter-rotate the shoulders during a stride.
    Vec body(double x, double y, double z) const {
        double a=x*std::cos(twist)-y*std::sin(twist);
        double b=y*std::cos(twist)+x*std::sin(twist);
        return hip+Vec{a,b*std::cos(lean)+z*std::sin(lean),
                        z*std::cos(lean)-b*std::sin(lean)};
    }
    Vec leg(int sign, double step, double lift) {
        Vec root=hip+Vec{3.1*sign,0,0};
        Vec ankle{sign*(5.17+fall*1.8),step+22*fall,2+lift};
        Vec knee=joint(root,ankle,10.2,Vec{.18*sign,1-fall,fall});
        bool bare=&suit.legs==&skin;
        double r=bare ? 2.2 : 2.8;
        tube(root,knee,3,3,r,r,suit.legs);
        oval(knee,r,r,r,suit.legs);
        tube(knee,ankle,r,r,1.65,1.65,suit.legs);
        if (!bare && race!="IN") {
            auto cuff=mix(ankle,knee,.46);
            rod(ankle,cuff,2.1,hide);
            rod(cuff,mix(ankle,knee,.58),2.22,flax);
        }
        // Let the planted foot roll forward as the heel lifts.
        Vec foot=ankle+Vec{1.07*sign,2.24-fall*2.4,-.31+fall-.31*lift};
        oval(foot,2.28,4.12,1.71,bare ? skin : hide);
        if (race=="GR" || race=="JA" || race=="EG" || race=="IN")
            rod(foot+Vec{-2,0,1},foot+Vec{2,0,1},.72,hide);
        return knee;
    }

    void dress(Vec leftKnee, Vec rightKnee) {
        const auto& skirt=race=="EG" ? linen : race=="ZU" ? russet : race=="IN" ? flax : coat;
        Vec waist=body(0,0,3.5), chest=body(0,0,14);
        // The hem rides over the raised knee. Keep the border on the same
        // surface so it follows the fabric through the stride.
        Vec bend=(rightKnee+leftKnee)*.5-hip;
        Vec turn=rightKnee-leftKnee;
        double drape=(1-fall)*suit.skirt/10;
        double lift=std::max(0.,bend.z+std::abs(turn.z)*.5+9.);
        Vec hem=hip+Vec{0,fall*6+drape*bend.y,-suit.skirt*(1-fall)};
        Vec across={8.54+.42*drape,.75*drape*turn.y,.62*drape*turn.z};
        Vec depth={0,6.28+.17*std::abs(turn.y),drape*lift};
        Vec seam=body(0,0,1.79);
        double folds=.041+.003*suit.skirt;
        Ring bottom=ring(hem,across,depth,folds);
        Ring border=ring(mix(hem,seam,.14),mix(across,side*5.1,.14),
                         mix(depth,front*3.7,.14),folds);
        Ring top=ring(seam,side*5.91,front*4.35,.028);
        cap(hem,bottom,false,trim);
        band(bottom,border,trim);
        band(border,top,skirt);
        cap(seam,top,true,skirt);
        tube(waist,chest,4.7,3.45,6.35,4.1,coat);
        tube(chest,body(0,0,16.3),6.35,4.1,3.3,2.8,coat);
        // Crossed lapels, folded shawls and shoulder straps.
        if (race=="CH" || race=="JA" || race=="PE") {
            auto& edge=race=="CH" ? indigo : flax;
            rod(body(3,2,16),body(-.6,4,10),1.15,edge);
            rod(body(-3,2,16),body(.3,4,10),1.22,edge);
            rod(body(.3,4,10),body(3,3,4),1.05,edge);
        } else if (race=="GR" || race=="IN" || race=="MA" || race=="ZU") {
            rod(body(-4,0,16),body(-2,4,12),1.9,team);
            rod(body(-2,4,12),body(4,2.6,5),1.85,team);
            rod(body(-4,0,16),body(-2,-4,12),1.9,team);
            rod(body(-2,-4,12),body(4,-2.6,5),1.85,team);
            oval(body(-3,4.4,13),1.15,1,1.25,gold);
        } else {
            tube(body(0,0,14.6),body(0,0,16.7),5.4,4,3.3,3,team);
            rod(body(0,3.9,14.8),body(0,3.9,10),.85,trim);
        }
        tube(body(0,0,1.2),body(0,0,4.6),6.25,4.7,5.36,4,team);
        tube(body(0,0,1),body(0,0,2),6.3,4.8,6.1,4.65,hide);
        oval(body(.4,4.5,2.6),1.33,.75,1.22,gold);
        // Belt pouch and a folded sash, visible in profile and from behind.
        oval(body(-5.7,-1,.2),2,2.35,2.4,russet);
        rod(body(-6,-2.6,1.3),body(-6,1.1,1.3),.8,hide);
        tube(body(4,-3.6,2.8),hem+Vec{5,-4.4,-1},1.6,1,1.25,.75,team);
        if (race=="VI" || race=="NO") {
            tube(body(0,0,11),body(0,0,16.3),7,4.9,5,3.9,race=="VI"?flax:team);
            oval(body(2,4.5,13),1.3,1,1.3,gold);
        }
    }

    void head() {
        rod(body(0,0,14),body(0,.6,20),2.42,skin);
        oval(body(0,.82,21.2),4.28,4.05,5.15,skin);
        for (int s : {-1,1}) {
            oval(body(s*3.85,.82,20.7),.92,1.15,1.38,skin);
            oval(body(s*1.61,4.18,21.22),.86,.71,.63,black);
            rod(body(s*.85,4.1,22.4),body(s*2.37,3.85,22.4),.45,hair);
        }
        oval(body(0,4.48,20.3),.87,1.18,1.17,skin);
        rod(body(-1,4.06,18.6),body(1,4.06,18.6),.44,russet);
        oval(body(0,-.18,23.8),4.85,4.67,3.27,hair);
        oval(body(0,-1.92,21.75),4.44,3,4.13,hair);
        if (race=="CH" || race=="JA" || race=="MA") {
            oval(body(0,-1.8,27.6),2.42,2.57,2.12,hair);
            rod(body(0,-1.7,25.7),body(0,-1.7,26.96),2.26,team);
            if (race=="CH")
                rod(body(-3.5,-1.8,27),body(3.6,-1.8,27.8),.53,gold);
        }
        if (race=="PE" || race=="IN") {
            oval(body(0,0,24.8),5.75,5.32,4.45,linen);
            rod(body(-4.3,3.1,23.9),body(3.7,4.0,26.7),1.25,flax);
            tube(body(0,0,23),body(0,0,24.7),5.45,5.1,5.84,5.3,team);
            rod(body(3,-4,24),body(4,-4.5,15),1.5,linen);
        } else if (race=="MA" || race=="EG" || race=="ZU" || race=="JA") {
            tube(body(0,.2,22.9),body(0,.2,24.9),4.77,4.6,5.11,4.89,team);
            if (race=="MA" || race=="EG")
                oval(body(0,4.95,24),1.24,.89,1.34,gold);
        }
        if (race=="VI" || race=="GR" || race=="PE" || race=="NO") {
            for (int s : {-1,1})
                rod(body(3.35*s,1.5,20.7),body(s*1.5,3.41,17.9),1.3,hair);
            oval(body(0,3.38,17.8),2.85,1.91,race=="VI" ? 3.7:2.26,hair);
            if (race=="VI") oval(body(0,-3,19.2),4.5,2.5,5.1,hair);
        }
    }

    void arm(int sign, Vec hand) {
        Vec shoulder=body(sign*6.41,0,13.7);
        Vec elbow=joint(shoulder,hand,7.87,Vec{.81*sign,-.87,-1.39});
        const auto& upper=suit.sleeve ? coat : skin;
        oval(shoulder,2.96,3,2.85,upper);
        double r=suit.sleeve>.4 ? 2.86 : 2.06;
        tube(shoulder,elbow,2.94,2.94,r,r,upper);
        oval(elbow,r,r,r,upper);
        tube(elbow,hand,2,2,1.47,1.47,skin);
        if (suit.sleeve>.5) {
            Vec cuff=mix(elbow,hand,2*suit.sleeve-1);
            tube(elbow,cuff,r,r,2.5,2.5,coat);
            rod(mix(cuff,elbow,.33),cuff,2.6,trim);
        }
        Vec band=mix(shoulder,elbow,.38);
        rod(band,mix(shoulder,elbow,.73),3.03,team);
        oval(hand,1.92,1.86,2.28,skin);
    }

    void implement(Vec hand, const std::string& action) {
        if (action=="S") {
            Vec shaft=unit({.8,-.1,.6});
            rod(hand-shaft*6,hand+shaft*6,1.84,flax);
            for (int s : {-1,1}) {
                rod(hand+shaft*(s*5.8),hand+shaft*(s*6.6),1.2,hide);
                rod(hand+shaft*(s*2.8),hand+shaft*(s*3.6),1.92,trim);
            }
            return;
        }
        Vec shaft=unit({-.52,-.21,1});
        Vec end=hand+shaft*13;
        Vec across=unit({.52,1,.48});
        rod(hand-shaft*6,end,.97,russet);
        if (action=="H") {
            rod(end-across*4,end+across*4,2.45,hide);
            for (int s : {-1,1})
                rod(end+across*(s*2.5),end+across*(s*3.4),2.58,iron);
        } else {
            for (int s : {-1,1})
                tube(end,end+across*(s*8)-shaft*2,1.64,1.89,.48,.5,iron);
        }
    }

    Bytes pose(const std::string& action, int f) {
        // M1, M2, M3, M1, M4, M5. The first pose also serves as idle.
        bool tool=action=="H" || action=="P" || action=="S";
        bool guard=action[0]=='G', walk=action.back()=='M' || tool;
        bool dying=action=="D", archery=action=="B" && suit.bow;
        bool strike=!guard && !walk && !dying && !archery;
        // In each half-cycle the raised knee precedes full extension.
        double stride=walk ? std::array<double,5>{0,.54,1,-.54,-1}[f-1] : 0;
        double swing=walk && (f==2 || f==4) ? 5.1 : 0;
        bool rest=walk && f==1;
        double hit=0;
        if (strike) {
            int count=action=="A" ? suit.strikes : race=="JA" ? 8 : race=="VI" ? 5 : 4;
            hit=std::min(1.,double(f)/count);
        }
        fall=dying ? std::array<double,5>{.03,.23,.55,.85,1}[f-1] : 0;
        double reach=strike ? std::exp(-std::pow((hit-.78)*5,2)) : 0;
        hip={.62*stride,fall*3+reach*2,21.74-std::abs(stride)*1.18
             -guard*1.86-reach*1.13-17.6*std::sin(fall*pi/2)};
        lean=.055+.105*std::abs(stride)+.19*reach+.18*guard-fall*1.62;
        // Open the chest toward the free arm in the shared idle pose.
        bool leftHandOnBelt=race=="NO" || race=="VI" || race=="GR";
        double turn=leftHandOnBelt ? -.18 : .18;
        twist=(rest ? turn : -.23*stride)+(strike ? .53*std::sin(hit*2*pi) : archery ? .83 : 0);
        double step=rest ? (leftHandOnBelt ? 1.57 : -1.3) : stride*9.78;
        if (strike || archery) step=6;
        Vec leftKnee=leg(-1,-step,stride<0 ? swing : 0);
        Vec rightKnee=leg(1,step,stride>0 ? swing : 0);
        dress(leftKnee,rightKnee);
        double shoulders=twist;
        twist*=.44;
        headCentre=body(0,0,17.5);
        drawingHead=true;
        head();
        drawingHead=false;
        twist=shoulders;
        for (int s : {-1,1}) {
            Vec hand=body(s*9.9,4.41-s*stride*7.94,1.19+std::abs(stride)*2.85-s*stride*1.86);
            if (rest) {
                hand=body(s*10.75,4.85+s*1.45,2.55+s*1.6);
                if (s>0 && (race=="CH" || race=="JA" || race=="PE" || race=="EG"))
                    hand=body(5.4,4.19,3.21);
                if (s<0 && leftHandOnBelt)
                    hand=body(-6.4,4.37,4.2);
                if (race=="IN" || race=="ZU")
                    hand=body(s*8.66,6.7+s,4.3-s*1.6);
            }
            if (guard) hand=body(s*3.9,8.6,16.4+s*1.3);
            if (dying) hand=body(s*(10+fall*8),2+fall,fall*8);
            if (tool && s<0) {
                hand=action=="S" ? body(-2.8,6.4,8+stride) : body(-9.6,6.37+stride*1.85,5.9);
                implement(hand,action);
            } else if (archery) {
                double draw=std::min(1.,f*.36);
                if (f>=5) draw=.26;
                Vec grip=hip+Vec{1,17.5,15.7};
                Vec nock=grip+Vec{-3,-draw*12,0};
                hand=s>0 ? grip : nock;
                if (s>0) {
                    for (int end : {-1,1}) {
                        Vec tip=grip+Vec{0,-4,end*13.};
                        Vec limb=grip+Vec{0,.5,end*6.6};
                        rod(grip,limb,.93,russet);
                        rod(limb,tip,.91,hide);
                        rod(tip,nock,.52,flax);
                    }
                    if (f<5) rod(nock,nock+front*16,.53,gold);
                }
            } else if (strike) {
                if (s<0) {
                    // A short wooden cudgel for close defence.
                    double angle=-.62+2.62*reach;
                    hand=body(-7+reach*4,3+reach*10.4,20.5-8*reach);
                    Vec shaft{-.15,std::sin(angle),std::cos(angle)};
                    tube(hand-shaft*2,hand+shaft*10,.78,.78,1.51,1.51,hide);
                    rod(hand+shaft*7.7,hand+shaft*9.2,1.53,russet);
                } else hand=body(6,6,9+3*reach);
            }
            arm(s,hand);
        }
        return bitmap();
    }
};

using Archive = std::map<std::string,Bytes>;

// Match SFRAME file keys, including shared poses across attacks and directions.
void generate(Archive& frames, const Costume& c) {
    for (int dir=1;dir<=5;++dir) {
        Model model(c,dir);
        auto render=[&](std::string action, std::string numbers) {
            for (char digit : numbers) {
                auto key=c.code+"-"+action+(action=="D" ? "" : std::to_string(dir))+"-"+digit;
                try {
                    frames.emplace(key,model.pose(action,digit-'0'));
                } catch (const std::exception& ex) {
                    throw std::runtime_error(key+": "+ex.what());
                }
                std::fill(model.shadow.begin(),model.shadow.end(),0);
                std::fill(model.image.begin(),model.image.end(),Sample{});
            }
        };
        render("M","12345");
        render("H","12345"); // hammer
        render("P","12345"); // pick
        render("S","12345"); // scroll
        render("A",std::string("1234567").substr(0,c.strikes));
        if (c.code=="NO" || c.code=="GR") render("G","1");
        if (c.code=="NO" || c.code=="GR" || c.code=="IN" || c.code=="ZU")
            render("GM","12345");
        if (c.code=="EG") render("B","12468");
        else if (c.bow) render("B","12345");
        else if (c.code=="JA") render("B","12345678");
        else if (c.code=="VI") render("B","345");
        else if (c.code=="ZU") render("B","8");
        else if (c.code=="IN") { render("B","1234"); render("C","1234"); }
        if (dir==2) render("D","12345");
    }
}

// Standard ResourceIdx archive with an extra signed x/y pair per ICN.
void write(const Archive& frames, const char* path) {
    std::ofstream out(path,std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    auto number=[&](unsigned n, int bytes) {
        for (int i=0;i<bytes;++i) out.put(char(n>>(8*i)));
    };
    number(frames.size(),2);
    unsigned offset=2+13*(frames.size()+1);
    for (const auto& [key,pixels] : frames) {
        out.write((key+std::string(9-key.size(),0)).data(),9);
        number(offset,4);
        offset+=pixels.size();
    }
    out.write(std::string(9,0).data(),9);
    number(offset,4);
    for (const auto& entry : frames)
        out.write(reinterpret_cast<const char*>(entry.second.data()),entry.second.size());
    out.close();
}
} // namespace

int main(int argc, char** argv) {
    if (argc!=2) {
        std::cerr<<"usage: civilian OUTPUT.RES\n";
        return 1;
    }
    Archive frames;
    // Each worker owns its depth buffers. Merge by key for stable archive order.
    std::vector<std::future<Archive>> renders;
    for (const auto& c : costumes) {
        renders.emplace_back(std::async(std::launch::async,[&c] {
            Archive poses;
            generate(poses,c);
            return poses;
        }));
    }
    for (auto& render : renders) frames.merge(render.get());
    write(frames,argv[1]);
    std::cout<<frames.size()<<" civilian poses\n";
}
