// Photovisio Linux — GPL-3.0
#pragma once
#include <QtWidgets>
#include <array>
#include <cmath>

struct Corrections {
    enum { Light, Contrast, Saturation, Gamma, Sharp, Red, Green, Blue, Count };
    std::array<int,Count> level{};
    bool automatic=false;
    bool neutral() const {
        return !automatic && std::all_of(level.begin(),level.end(),[](int v){return v==0;});
    }
    QVariantList values() const {
        QVariantList result;
        for (auto v:level) result<<v;
        return result<<automatic;
    }
    static Corrections read(const QVariant &v) {
        auto list=v.toList();
        Corrections c;
        if (list.size()==Count+1) {
            for (int i=0;i<Count;++i) c.level[i]=qBound(i==Sharp?0:-100,list[i].toInt(),100);
            c.automatic=list.last().toBool();
        }
        return c;
    }
    QImage apply(QImage input) const {
        if (neutral() || input.isNull()) return input;
        auto out=input.convertToFormat(QImage::Format_ARGB32);
        if (out.isNull()) return {};
        int low=0,high=255;
        if (automatic) {
            std::array<int,256> histogram{};
            int samples=0;
            for (int y=0;y<out.height();y+=3) {
                auto p=reinterpret_cast<const QRgb*>(out.constScanLine(y));
                for (int x=0;x<out.width();x+=3) if (qAlpha(p[x])) { ++histogram[qGray(p[x])]; ++samples; }
            }
            int a=0,b=0;
            while (low<255 && (a+=histogram[low])<=samples/100) ++low;
            while (high>0 && (b+=histogram[high])<=samples/100) --high;
            if (high-low<20) {low=0;high=255;}
        }
        int lut[3][256];
        for (int i=0;i<256;++i) {
            double v=(i-low)*255.0/(high-low);
            v=(v-128)*(1+level[Contrast]*0.01)+128+level[Light]*2.55;
            v=255*std::pow(qBound(0.,v/255.,1.),std::exp2(-level[Gamma]*.01));
            for (int k=0;k<3;++k) lut[k][i]=qBound(0,qRound(v)+level[Red+k],255);
        }
        for (int y=0;y<out.height();++y) {
            auto p=reinterpret_cast<QRgb*>(out.scanLine(y));
            for (int x=0;x<out.width();++x) {
                auto c=p[x];
                int r=lut[0][qRed(c)],g=lut[1][qGreen(c)],b=lut[2][qBlue(c)];
                int l=qGray(r,g,b);
                auto sat=[&](int n){return qBound(0,n+(n-l)*level[Saturation]/100,255);};
                p[x]=qRgba(sat(r),sat(g),sat(b),qAlpha(c));
            }
        }
        if (level[Sharp]) {
            auto source=out;
            for (int y=1;y<out.height()-1;++y) {
                auto p=reinterpret_cast<QRgb*>(out.scanLine(y));
                auto s=reinterpret_cast<const QRgb*>(source.constScanLine(y));
                int w=source.bytesPerLine()/4;
                for (int x=1;x<out.width()-1;++x) {
                    auto f=[&](int shift){
                        auto at=[&](int i){return int((s[x+i]>>shift)&255);};
                        return qBound(0,at(0)+(4*at(0)-at(-1)-at(1)-at(w)-at(-w))*level[Sharp]/200,255);
                    };
                    p[x]=qRgba(f(16),f(8),f(0),qAlpha(s[x]));
                }
            }
        }
        return out;
    }
};
