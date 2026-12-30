// The passes of the two filters for the game's pictures (art.cpp), as compute shaders.
//
// ScaleFX: Copyright (c) 2016 Sp00kyFox - ScaleFX@web.de
// after its GLSL in HoMM3 HD+ mod: Copyright (c) 2026 baratorch
// super-xBR: Copyright (c) 2015 Hyllian - sergiogdb@gmail.com, after its GLSL in libretro/glsl-shaders
// All of them under the MIT License:
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
#pragma once
namespace hd {
static const char* const SCALEFX_CS[4] = {
R"(
// Reference: http://www.compuphase.com/cmetric.htm
float dist(vec3 A, vec3 B)
{
	float r = 0.5 * (A.r + B.r);
	vec3 d = A - B;
	vec3 c = vec3(2. + r, 4., 3. - r);

	return sqrt(dot(c*d, d)) / 3.;
}

vec4 pass(ivec2 p)
{
	/*	grid		metric

		A B C		x y z
		  E F		  o w
	*/

	// read texels
	vec3 A = keyed(p + ivec2(-1, -1));
	vec3 B = keyed(p + ivec2(0, -1));
	vec3 C = keyed(p + ivec2(1, -1));
	vec3 E = keyed(p + ivec2(0, 0));
	vec3 F = keyed(p + ivec2(1, 0));
	// output
	return vec4(dist(E,A), dist(E,B), dist(E,C), dist(E,F));
}
)",
R"(
#define SFX_CLR 0.5
#define SFX_SAA 1.0
// corner strength
float str(float d, vec2 a, vec2 b){
	float diff = a.x - a.y;
	float wght1 = max(SFX_CLR - d, 0.) / SFX_CLR;
	float wght2 = clamp((1.-d) + (min(a.x, b.x) + a.x > min(a.y, b.y) + a.y ? diff : -diff), 0., 1.);
	return (SFX_SAA == 1. || 2.*d < a.x + a.y) ? (wght1 * wght2) * (a.x * a.y) : 0.;
}

vec4 pass(ivec2 p)
{
	/*	grid		metric		pattern

		A B		x y z		x y
		D E F		  o w		w z
		G H I
	*/

	// metric data
	vec4 A = prev(p + ivec2(-1, -1)), B = prev(p + ivec2(0, -1));
	vec4 D = prev(p + ivec2(-1, 0)), E = prev(p + ivec2(0, 0)), F = prev(p + ivec2(1, 0));
	vec4 G = prev(p + ivec2(-1, 1)), H = prev(p + ivec2(0, 1)), I = prev(p + ivec2(1, 1));

	// corner strength
	vec4 res;
	res.x = str(D.z, vec2(D.w, E.y), vec2(A.w, D.y));
	res.y = str(F.x, vec2(E.w, E.y), vec2(B.w, F.y));
	res.z = str(H.z, vec2(E.w, H.y), vec2(H.w, I.y));
	res.w = str(H.x, vec2(D.w, H.y), vec2(G.w, G.y));

	return res;
}
)",
R"(
#define LE(x, y) (1. - step(y, x))
#define GE(x, y) (1. - step(x, y))
#define LEQ(x, y) step(x, y)
#define GEQ(x, y) step(y, x)
#define NOT(x) (1. - (x))

// corner dominance at junctions
vec4 dom(vec3 x, vec3 y, vec3 z, vec3 w){
	return 2. * vec4(x.y, y.y, z.y, w.y) - (vec4(x.x, y.x, z.x, w.x) + vec4(x.z, y.z, z.z, w.z));
}

// necessary but not sufficient junction condition for orthogonal edges
float clear(vec2 crn, vec2 a, vec2 b){
	return (crn.x >= max(min(a.x, a.y), min(b.x, b.y))) && (crn.y >= max(min(a.x, b.y), min(b.x, a.y))) ? 1. : 0.;
}

vec4 pass(ivec2 p)
{
	/*	grid		metric		pattern

		A B C		x y z		x y
		D E F		  o w		w z
		G H I
	*/

	// metric data
	vec4 A = prev2(p + ivec2(-1, -1)), B = prev2(p + ivec2(0, -1));
	vec4 D = prev2(p + ivec2(-1, 0)), E = prev2(p + ivec2(0, 0)), F = prev2(p + ivec2(1, 0));
	vec4 G = prev2(p + ivec2(-1, 1)), H = prev2(p + ivec2(0, 1)), I = prev2(p + ivec2(1, 1));

	// strength data
	vec4 As = prev(p + ivec2(-1, -1)), Bs = prev(p + ivec2(0, -1)), Cs = prev(p + ivec2(1, -1));
	vec4 Ds = prev(p + ivec2(-1, 0)), Es = prev(p + ivec2(0, 0)), Fs = prev(p + ivec2(1, 0));
	vec4 Gs = prev(p + ivec2(-1, 1)), Hs = prev(p + ivec2(0, 1)), Is = prev(p + ivec2(1, 1));

	// strength & dominance junctions
	vec4 jSx = vec4(As.z, Bs.w, Es.x, Ds.y), jDx = dom(As.yzw, Bs.zwx, Es.wxy, Ds.xyz);
	vec4 jSy = vec4(Bs.z, Cs.w, Fs.x, Es.y), jDy = dom(Bs.yzw, Cs.zwx, Fs.wxy, Es.xyz);
	vec4 jSz = vec4(Es.z, Fs.w, Is.x, Hs.y), jDz = dom(Es.yzw, Fs.zwx, Is.wxy, Hs.xyz);
	vec4 jSw = vec4(Ds.z, Es.w, Hs.x, Gs.y), jDw = dom(Ds.yzw, Es.zwx, Hs.wxy, Gs.xyz);

	// majority vote for ambiguous dominance junctions
	vec4 zero4 = vec4(0.);
	vec4 jx = min(GE(jDx, zero4) * (LEQ(jDx.yzwx, zero4) * LEQ(jDx.wxyz, zero4) + GE(jDx + jDx.zwxy, jDx.yzwx + jDx.wxyz)), 1.);
	vec4 jy = min(GE(jDy, zero4) * (LEQ(jDy.yzwx, zero4) * LEQ(jDy.wxyz, zero4) + GE(jDy + jDy.zwxy, jDy.yzwx + jDy.wxyz)), 1.);
	vec4 jz = min(GE(jDz, zero4) * (LEQ(jDz.yzwx, zero4) * LEQ(jDz.wxyz, zero4) + GE(jDz + jDz.zwxy, jDz.yzwx + jDz.wxyz)), 1.);
	vec4 jw = min(GE(jDw, zero4) * (LEQ(jDw.yzwx, zero4) * LEQ(jDw.wxyz, zero4) + GE(jDw + jDw.zwxy, jDw.yzwx + jDw.wxyz)), 1.);

	// inject strength without creating new contradictions
	vec4 res;
	res.x = min(jx.z + NOT(jx.y) * NOT(jx.w) * GE(jSx.z, 0.) * (jx.x + GE(jSx.x + jSx.z, jSx.y + jSx.w)), 1.);
	res.y = min(jy.w + NOT(jy.z) * NOT(jy.x) * GE(jSy.w, 0.) * (jy.y + GE(jSy.y + jSy.w, jSy.x + jSy.z)), 1.);
	res.z = min(jz.x + NOT(jz.w) * NOT(jz.y) * GE(jSz.x, 0.) * (jz.z + GE(jSz.x + jSz.z, jSz.y + jSz.w)), 1.);
	res.w = min(jw.y + NOT(jw.x) * NOT(jw.z) * GE(jSw.y, 0.) * (jw.w + GE(jSw.y + jSw.w, jSw.x + jSw.z)), 1.);

	// single pixel & end of line detection
	res = min(res * (vec4(jx.z, jy.w, jz.x, jw.y) + NOT(res.wxyz * res.yzwx)), 1.);

	// output

	vec4 clr;
	clr.x = clear(vec2(D.z, E.x), vec2(D.w, E.y), vec2(A.w, D.y));
	clr.y = clear(vec2(F.x, E.z), vec2(E.w, E.y), vec2(B.w, F.y));
	clr.z = clear(vec2(H.z, I.x), vec2(E.w, H.y), vec2(H.w, I.y));
	clr.w = clear(vec2(H.x, G.z), vec2(D.w, H.y), vec2(G.w, G.y));

	vec4 h = vec4(min(D.w, A.w), min(E.w, B.w), min(E.w, H.w), min(D.w, G.w));
	vec4 v = vec4(min(E.y, D.y), min(E.y, F.y), min(H.y, I.y), min(H.y, G.y));

	vec4 or   = GE(h + vec4(D.w, E.w, E.w, D.w), v + vec4(E.y, E.y, H.y, H.y));	// orientation
	vec4 hori = LE(h, v) * clr;	// horizontal edges
	vec4 vert = GE(h, v) * clr;	// vertical edges

	return (res + 2. * hori + 4. * vert + 8. * or) / 15.;
}
)",
R"(
#define SFX_SCN 1.0
// extract first bool4 from float4 - corners
bvec4 loadCorn(vec4 x){
	return bvec4(floor(mod(x*15. + 0.5, 2.)));
}

// extract second bool4 from float4 - horizontal edges
bvec4 loadHori(vec4 x){
	return bvec4(floor(mod(x*7.5 + 0.25, 2.)));
}

// extract third bool4 from float4 - vertical edges
bvec4 loadVert(vec4 x){
	return bvec4(floor(mod(x*3.75 + 0.125, 2.)));
}

// extract fourth bool4 from float4 - orientation
bvec4 loadOr(vec4 x){
	return bvec4(floor(mod(x*1.875 + 0.0625, 2.)));
}

vec4 pass(ivec2 p)
{
	/*	grid		corners		mids

		  B		x   y	  	  x
		D E F				w   y
		  H		w   z	  	  z
	*/

	// read data
	vec4 E = prev(p + ivec2(0, 0));
	vec4 D = prev(p + ivec2(-1, 0)), D0 = prev(p + ivec2(-2, 0)), D1 = prev(p + ivec2(-3, 0));
	vec4 F = prev(p + ivec2(1, 0)), F0 = prev(p + ivec2(2, 0)), F1 = prev(p + ivec2(3, 0));
	vec4 B = prev(p + ivec2(0, -1)), B0 = prev(p + ivec2(0, -2)), B1 = prev(p + ivec2(0, -3));
	vec4 H = prev(p + ivec2(0, 1)), H0 = prev(p + ivec2(0, 2)), H1 = prev(p + ivec2(0, 3));
	// extract data
	bvec4 Ec = loadCorn(E), Eh = loadHori(E), Ev = loadVert(E), Eo = loadOr(E);
	bvec4 Dc = loadCorn(D),	Dh = loadHori(D), Do = loadOr(D), D0c = loadCorn(D0), D0h = loadHori(D0), D1h = loadHori(D1);
	bvec4 Fc = loadCorn(F),	Fh = loadHori(F), Fo = loadOr(F), F0c = loadCorn(F0), F0h = loadHori(F0), F1h = loadHori(F1);
	bvec4 Bc = loadCorn(B),	Bv = loadVert(B), Bo = loadOr(B), B0c = loadCorn(B0), B0v = loadVert(B0), B1v = loadVert(B1);
	bvec4 Hc = loadCorn(H),	Hv = loadVert(H), Ho = loadOr(H), H0c = loadCorn(H0), H0v = loadVert(H0), H1v = loadVert(H1);

	// lvl1 corners (hori, vert)
	bool lvl1x = Ec.x && (Dc.z || Bc.z || SFX_SCN == 1.);
	bool lvl1y = Ec.y && (Fc.w || Bc.w || SFX_SCN == 1.);
	bool lvl1z = Ec.z && (Fc.x || Hc.x || SFX_SCN == 1.);
	bool lvl1w = Ec.w && (Dc.y || Hc.y || SFX_SCN == 1.);

	// lvl2 mid (left, right / up, down)
	bvec2 lvl2x = bvec2((Ec.x && Eh.y) && Dc.z, (Ec.y && Eh.x) && Fc.w);
	bvec2 lvl2y = bvec2((Ec.y && Ev.z) && Bc.w, (Ec.z && Ev.y) && Hc.x);
	bvec2 lvl2z = bvec2((Ec.w && Eh.z) && Dc.y, (Ec.z && Eh.w) && Fc.x);
	bvec2 lvl2w = bvec2((Ec.x && Ev.w) && Bc.z, (Ec.w && Ev.x) && Hc.y);

	// lvl3 corners (hori, vert)
	bvec2 lvl3x = bvec2(lvl2x.y && (Dh.y && Dh.x) && Fh.z, lvl2w.y && (Bv.w && Bv.x) && Hv.z);
	bvec2 lvl3y = bvec2(lvl2x.x && (Fh.x && Fh.y) && Dh.w, lvl2y.y && (Bv.z && Bv.y) && Hv.w);
	bvec2 lvl3z = bvec2(lvl2z.x && (Fh.w && Fh.z) && Dh.x, lvl2y.x && (Hv.y && Hv.z) && Bv.x);
	bvec2 lvl3w = bvec2(lvl2z.y && (Dh.z && Dh.w) && Fh.y, lvl2w.x && (Hv.x && Hv.w) && Bv.y);

	// lvl4 corners (hori, vert)
	bvec2 lvl4x = bvec2((Dc.x && Dh.y && Eh.x && Eh.y && Fh.x && Fh.y) && (D0c.z && D0h.w), (Bc.x && Bv.w && Ev.x && Ev.w && Hv.x && Hv.w) && (B0c.z && B0v.y));
	bvec2 lvl4y = bvec2((Fc.y && Fh.x && Eh.y && Eh.x && Dh.y && Dh.x) && (F0c.w && F0h.z), (Bc.y && Bv.z && Ev.y && Ev.z && Hv.y && Hv.z) && (B0c.w && B0v.x));
	bvec2 lvl4z = bvec2((Fc.z && Fh.w && Eh.z && Eh.w && Dh.z && Dh.w) && (F0c.x && F0h.y), (Hc.z && Hv.y && Ev.z && Ev.y && Bv.z && Bv.y) && (H0c.x && H0v.w));
	bvec2 lvl4w = bvec2((Dc.w && Dh.z && Eh.w && Eh.z && Fh.w && Fh.z) && (D0c.y && D0h.x), (Hc.w && Hv.x && Ev.w && Ev.x && Bv.w && Bv.x) && (H0c.y && H0v.z));

	// lvl5 mid (left, right / up, down)
	bvec2 lvl5x = bvec2(lvl4x.x && (F0h.x && F0h.y) && (D1h.z && D1h.w), lvl4y.x && (D0h.y && D0h.x) && (F1h.w && F1h.z));
	bvec2 lvl5y = bvec2(lvl4y.y && (H0v.y && H0v.z) && (B1v.w && B1v.x), lvl4z.y && (B0v.z && B0v.y) && (H1v.x && H1v.w));
	bvec2 lvl5z = bvec2(lvl4w.x && (F0h.w && F0h.z) && (D1h.y && D1h.x), lvl4z.x && (D0h.z && D0h.w) && (F1h.x && F1h.y));
	bvec2 lvl5w = bvec2(lvl4x.y && (H0v.x && H0v.w) && (B1v.z && B1v.y), lvl4w.y && (B0v.w && B0v.x) && (H1v.y && H1v.z));

	// lvl6 corners (hori, vert)
	bvec2 lvl6x = bvec2(lvl5x.y && (D1h.y && D1h.x), lvl5w.y && (B1v.w && B1v.x));
	bvec2 lvl6y = bvec2(lvl5x.x && (F1h.x && F1h.y), lvl5y.y && (B1v.z && B1v.y));
	bvec2 lvl6z = bvec2(lvl5z.x && (F1h.w && F1h.z), lvl5y.x && (H1v.y && H1v.z));
	bvec2 lvl6w = bvec2(lvl5z.y && (D1h.z && D1h.w), lvl5w.x && (H1v.x && H1v.w));

	// subpixels - 0 = E, 1 = D, 2 = D0, 3 = F, 4 = F0, 5 = B, 6 = B0, 7 = H, 8 = H0

	vec4 crn;
	crn.x = (lvl1x && Eo.x || lvl3x.x && Eo.y || lvl4x.x && Do.x || lvl6x.x && Fo.y) ? 5. : (lvl1x || lvl3x.y && !Eo.w || lvl4x.y && !Bo.x || lvl6x.y && !Ho.w) ? 1. : lvl3x.x ? 3. : lvl3x.y ? 7. : lvl4x.x ? 2. : lvl4x.y ? 6. : lvl6x.x ? 4. : lvl6x.y ? 8. : 0.;
	crn.y = (lvl1y && Eo.y || lvl3y.x && Eo.x || lvl4y.x && Fo.y || lvl6y.x && Do.x) ? 5. : (lvl1y || lvl3y.y && !Eo.z || lvl4y.y && !Bo.y || lvl6y.y && !Ho.z) ? 3. : lvl3y.x ? 1. : lvl3y.y ? 7. : lvl4y.x ? 4. : lvl4y.y ? 6. : lvl6y.x ? 2. : lvl6y.y ? 8. : 0.;
	crn.z = (lvl1z && Eo.z || lvl3z.x && Eo.w || lvl4z.x && Fo.z || lvl6z.x && Do.w) ? 7. : (lvl1z || lvl3z.y && !Eo.y || lvl4z.y && !Ho.z || lvl6z.y && !Bo.y) ? 3. : lvl3z.x ? 1. : lvl3z.y ? 5. : lvl4z.x ? 4. : lvl4z.y ? 8. : lvl6z.x ? 2. : lvl6z.y ? 6. : 0.;
	crn.w = (lvl1w && Eo.w || lvl3w.x && Eo.z || lvl4w.x && Do.w || lvl6w.x && Fo.z) ? 7. : (lvl1w || lvl3w.y && !Eo.x || lvl4w.y && !Ho.w || lvl6w.y && !Bo.x) ? 1. : lvl3w.x ? 3. : lvl3w.y ? 5. : lvl4w.x ? 2. : lvl4w.y ? 8. : lvl6w.x ? 4. : lvl6w.y ? 6. : 0.;

	vec4 mid;
	mid.x = (lvl2x.x &&  Eo.x || lvl2x.y &&  Eo.y || lvl5x.x &&  Do.x || lvl5x.y &&  Fo.y) ? 5. : lvl2x.x ? 1. : lvl2x.y ? 3. : lvl5x.x ? 2. : lvl5x.y ? 4. : (Ec.x && Dc.z && Ec.y && Fc.w) ? ( Eo.x ?  Eo.y ? 5. : 3. : 1.) : 0.;
	mid.y = (lvl2y.x && !Eo.y || lvl2y.y && !Eo.z || lvl5y.x && !Bo.y || lvl5y.y && !Ho.z) ? 3. : lvl2y.x ? 5. : lvl2y.y ? 7. : lvl5y.x ? 6. : lvl5y.y ? 8. : (Ec.y && Bc.w && Ec.z && Hc.x) ? (!Eo.y ? !Eo.z ? 3. : 7. : 5.) : 0.;
	mid.z = (lvl2z.x &&  Eo.w || lvl2z.y &&  Eo.z || lvl5z.x &&  Do.w || lvl5z.y &&  Fo.z) ? 7. : lvl2z.x ? 1. : lvl2z.y ? 3. : lvl5z.x ? 2. : lvl5z.y ? 4. : (Ec.z && Fc.x && Ec.w && Dc.y) ? ( Eo.z ?  Eo.w ? 7. : 1. : 3.) : 0.;
	mid.w = (lvl2w.x && !Eo.x || lvl2w.y && !Eo.w || lvl5w.x && !Bo.x || lvl5w.y && !Ho.w) ? 1. : lvl2w.x ? 5. : lvl2w.y ? 7. : lvl5w.x ? 6. : lvl5w.y ? 8. : (Ec.w && Hc.y && Ec.x && Bc.z) ? (!Eo.w ? !Eo.x ? 1. : 5. : 7.) : 0.;

	// ouput
	return (crn + 9. * mid) / 80.;
}
)" };

// Twice as large, by brightness alone. In the doubled picture the art's pixels are the even ones; the first pass makes
// those between four of them, the second the rest, and the third moves it all by half a pixel, to where 2 x 2 belong.
static const char* const SUPER_XBR_HEAD = R"(
float w[6]; // of the differences; set by each pass
float df(float a, float b) { return abs(a - b); }
float along(float b0, float b1, float c0, float c1, float c2, float d0, float d1, float d2, float d3, float e1, float e2, float e3, float f2, float f3)
{
	return w[0] * (df(c1, c2) + df(c1, c0) + df(e2, e1) + df(e2, e3)) + w[1] * (df(d2, d3) + df(d0, d1)) + w[2] * (df(d1, d3) + df(d0, d2)) + w[3] * df(d1, d2) + w[4] * (df(c0, c2) + df(e1, e3)) + w[5] * (df(b0, b1) + df(f2, f3));
}
float straight(float i1, float i2, float i3, float i4, float e1, float e2, float e3, float e4)
{
	return w[3] * (df(i1, i2) + df(i3, i4)) + w[0] * (df(i1, e1) + df(i2, e2) + df(i3, e3) + df(i4, e4)) + w[2] * (df(i1, e2) + df(i3, e4) + df(e1, i2) + df(e3, i4));
}
float four(float k, float m, float a, float b, float c, float d) { return (k + m) * (b + c) - k * (a + d); }
float between(mat4 m, float k1, float k2) // the middle of 4 x 4, m[row][column]
{
	float P0 = m[0][0], B = m[0][1], C = m[0][2], P1 = m[0][3], D = m[1][0], E = m[1][1], F = m[1][2], F4 = m[1][3], G = m[2][0], H = m[2][1], I = m[2][2], I4 = m[2][3], P2 = m[3][0], H5 = m[3][1], I5 = m[3][2], P3 = m[3][3];
	float diagonal = along(D, B, G, E, C, P2, H, F, P1, H5, I, F4, I5, I4) - along(C, F4, B, F, I4, P0, E, I, P3, D, H, I5, G, H5);
	float level = straight(F, I, E, H, C, I5, B, H5) - straight(E, F, H, I, D, F4, G, I4);
	float c = mix(level >= 0.0 ? four(k2, 0.25, C + B, F + E, I + H, I5 + H5) : four(k2, 0.25, D + G, E + H, F + I, F4 + I4),
	              diagonal >= 0.0 ? four(k1, 0.5, P0, E, I, P3) : four(k1, 0.5, P2, H, F, P1), smoothstep(0.0, 0.6, abs(diagonal)));
	return clamp(c, min(min(E, F), min(H, I)), max(max(E, F), max(H, I)));
}
float twice(ivec2 p) { ivec2 s = p & 1; return prev(p >> 1)[s.y * 2 + s.x]; } // a pixel of the doubled picture
mat4 grid(ivec2 p, ivec2 x, ivec2 y) { mat4 m; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) m[j][i] = twice(p + i * x + j * y); return m; }
)";
static const char* const SUPER_XBR_CS[3] = {
R"(
float bright(ivec2 p) // where there is nothing, as bright as what is next to it: no line along the outline
{
	vec4 c = pic(p);
	if (c.a < 0.004) for (int k = 0; k < 9; k++) c += pic(p + ivec2(k % 3 - 1, k / 3 - 1));
	return dot(c.rgb, vec3(0.2126, 0.7152, 0.0722)) / max(c.a, 0.004);
}
vec4 pass(ivec2 p)
{
	w = float[](2.0, 1.0, -1.0, 4.0, -1.0, 1.0);
	mat4 m;
	for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) m[j][i] = bright(p + ivec2(i, j) - 1);
	return vec4(m[1][1], 0.0, 0.0, between(m, 0.129633, 0.087534));
}
)",
R"(
vec4 pass(ivec2 p)
{
	w = float[](8.0, 0.0, 0.0, 0.0, 0.0, 0.0);
	vec4 c = prev(p);
	c.y = between(grid(2 * p + ivec2(-2, 0), ivec2(1, -1), ivec2(1, 1)), 0.175068, 0.0648165);
	c.z = between(grid(2 * p + ivec2(0, -2), ivec2(-1, 1), ivec2(1, 1)), 0.175068, 0.0648165);
	return c;
}
)",
R"( // how much brighter than between the art's pixels each of the four is
vec4 pass(ivec2 p)
{
	w = float[](1.0, 0.0, 2.0, 3.0, -2.0, 1.0);
	vec4 o;
	for (int k = 0; k < 4; k++) {
		ivec2 s = ivec2(k & 1, k >> 1), d = s * 2 - 1;
		o[k] = between(grid(2 * p + s - 2, ivec2(1, 0), ivec2(0, 1)), 0.129633, 0.087534) - 0.5625 * prev(p).x - 0.1875 * (prev(p + ivec2(d.x, 0)).x + prev(p + ivec2(0, d.y)).x) - 0.0625 * prev(p + d).x;
	}
	return o + 128.0 / 255.0;
}
)" };
}
