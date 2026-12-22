#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
namespace synthyboy::mpcui {
// Canvas-local graph aperture; all coordinates and colours are supplied by the
// existing native layout/theme owner. No native controls are drawn here.
struct PlotRect {int x,y,width,height;};
struct PlotRange {double bottomDb,topDb;};
struct CurveStyle {std::uint32_t strokeRgba,fillRgba=0;float halfWidth=1;bool fill=false;double baselineDb=0;};
inline bool validPlot(PlotRect r,PlotRange range)noexcept {
 return r.x>=0&&r.y>=0&&r.width>1&&r.height>1&&r.x<=std::numeric_limits<int>::max()-r.width&&r.y<=std::numeric_limits<int>::max()-r.height&&std::isfinite(range.bottomDb)&&std::isfinite(range.topDb)&&range.topDb>range.bottomDb&&std::isfinite(range.topDb-range.bottomDb);
}
inline float dbToPlotRow(double db,PlotRect rect,PlotRange range)noexcept {
 return static_cast<float>(rect.y+(range.topDb-std::clamp(db,range.bottomDb,range.topDb))/(range.topDb-range.bottomDb)*(rect.height-1)+.5);
}
// Duck-typed directly against the audited SynthyBoy gpu::SceneBuilder API.
// The caller passes the backend's own point limit; it is not duplicated here.
// No new renderer, transport or GPU context. No allocation; caller owns rows.
// One component owns a plot aperture; restore the clip where capacity permits.
// An overflowed scene must be discarded by the caller.
template<class SceneBuilder,class DbAt>
bool emitCurve(SceneBuilder& scene,PlotRect rect,PlotRange range,CurveStyle style,std::size_t points,float* scratch,std::size_t scratchCount,std::size_t backendPointLimit,DbAt dbAt)noexcept {
 if(scene.overflow||!validPlot(rect,range)||!scratch||points<2||points>scratchCount||points>backendPointLimit||points>static_cast<std::size_t>(std::numeric_limits<int>::max())||!std::isfinite(style.halfWidth)||style.halfWidth<=0||!std::isfinite(style.baselineDb))return false;
 for(std::size_t i=0;i<points;++i){const double db=dbAt(i);if(!std::isfinite(db))return false;scratch[i]=dbToPlotRow(db,rect,range);}
 const auto clip=scene.clipBounds();float x0=static_cast<float>(rect.x),y0=static_cast<float>(rect.y),x1=static_cast<float>(rect.x+rect.width),y1=static_cast<float>(rect.y+rect.height);
 // The upstream empty clip (all zeros) means no clipping. Intersect any parent clip.
 if(clip[2]>clip[0]&&clip[3]>clip[1]){x0=std::max(x0,clip[0]);y0=std::max(y0,clip[1]);x1=std::min(x1,clip[2]);y1=std::min(y1,clip[3]);if(x1<=x0||y1<=y0)return true;}
 scene.clip(x0,y0,x1,y1);
 const auto first=scene.curve(scratch,static_cast<int>(points),rect.x,rect.width);
 if(first>=0){if(style.fill)scene.fill(dbToPlotRow(style.baselineDb,rect,range),style.fillRgba);scene.stroke(style.halfWidth,style.strokeRgba);}
 scene.clip(clip);
 return first>=0&&!scene.overflow;
}
}
