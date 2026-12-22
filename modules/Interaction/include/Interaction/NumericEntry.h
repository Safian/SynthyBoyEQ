#pragma once
// Text to value parsing for numeric entry. Deterministic and locale-free:
// optional sign, digits with '.' or ',' as the decimal mark, no exponent, and
// an optional unit suffix. Range validation belongs to the band validators.
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>

namespace synthyboy::dsp {

enum class NumericField {Frequency,Gain,Q};

namespace detail {
inline char lowerAscii(char c) noexcept {return (c>='A'&&c<='Z')?char(c-'A'+'a'):c;}
inline bool iequals(std::string_view a,std::string_view b) noexcept {
 if(a.size()!=b.size())return false;
 for(std::size_t i=0;i<a.size();++i)if(lowerAscii(a[i])!=lowerAscii(b[i]))return false;
 return true;
}
inline std::string_view trim(std::string_view s) noexcept {
 while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
 while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);
 return s;
}
}

// Frequency accepts "440", "440 Hz", "1.2k", "1,2 kHz". Gain accepts an
// optional "dB". Q accepts a bare number. Anything else is rejected.
inline std::optional<double> parseNumeric(std::string_view text,NumericField field) noexcept {
 using namespace detail;
 text=trim(text);
 std::size_t i=0;bool negative=false;
 if(i<text.size()&&(text[i]=='+'||text[i]=='-')){negative=text[i]=='-';++i;}
 // Integer mantissa and decimal places, divided once at the end: "0.7" is the
 // correctly rounded 0.7, not an accumulated sum of tenths.
 double mantissa=0,divisor=1;bool digits=false,fraction=false;
 for(;i<text.size();++i){
  const char c=text[i];
  if(c>='0'&&c<='9'){
   digits=true;
   if(mantissa>1e15)return {};
   mantissa=mantissa*10+(c-'0');
   if(fraction){divisor*=10;if(!std::isfinite(divisor))return {};}
  }else if((c=='.'||c==',')&&!fraction)fraction=true;
  else break;
 }
 if(!digits)return {};
 const auto unit=trim(text.substr(i));
 double multiplier=1;
 switch(field){
  case NumericField::Frequency:
   if(unit.empty()||iequals(unit,"hz"))multiplier=1;
   else if(iequals(unit,"k")||iequals(unit,"khz"))multiplier=1000;
   else return {};
   break;
  case NumericField::Gain:
   if(!unit.empty()&&!iequals(unit,"db"))return {};
   break;
  case NumericField::Q:
   if(!unit.empty())return {};
   break;
  default:return {};
 }
 const double result=(negative?-mantissa:mantissa)*multiplier/divisor;
 return std::isfinite(result)?std::optional<double>{result}:std::nullopt;
}

}
