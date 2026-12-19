#include <emmintrin.h>
// Eight pixels at a time. Keep the original integer BT.709 limited-range coefficients.
static inline void rgb8(unsigned char *y,unsigned char *uv,unsigned int *out){
 const __m128i z=_mm_setzero_si128();
 __m128i c=_mm_sub_epi16(_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i*)uv),z),_mm_set1_epi16(128));
 __m128i l=_mm_sub_epi16(_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i*)y),z),_mm_set1_epi16(16));
 __m128i one=_mm_set1_epi16(1),lm=_mm_set1_epi32((128<<16)+298);
 __m128i lo=_mm_madd_epi16(_mm_unpacklo_epi16(l,one),lm),hi=_mm_madd_epi16(_mm_unpackhi_epi16(l,one),lm);
 auto channel=[&](__m128i m){
  __m128i d=_mm_madd_epi16(c,m);
  __m128i a=_mm_srai_epi32(_mm_add_epi32(lo,_mm_unpacklo_epi32(d,d)),8);
  __m128i b=_mm_srai_epi32(_mm_add_epi32(hi,_mm_unpackhi_epi32(d,d)),8);
  return _mm_packus_epi16(_mm_packs_epi32(a,b),z);
 };
 __m128i r=channel(_mm_set1_epi32(459<<16)),g=channel(_mm_set_epi16(-136,-55,-136,-55,-136,-55,-136,-55)),b=channel(_mm_set1_epi32(541));
 __m128i bg=_mm_unpacklo_epi8(b,g),rx=_mm_unpacklo_epi8(r,z);
 _mm_storeu_si128((__m128i*)out,_mm_unpacklo_epi16(bg,rx));
 _mm_storeu_si128((__m128i*)(out+4),_mm_unpackhi_epi16(bg,rx));
}
