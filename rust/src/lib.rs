//! MiniPets — графическое ядро на Rust.
//!
//! Самые горячие функции отрисовки (вызываются каждый кадр для каждого питомца):
//!  * `mp_blit_pm`      — вывод премультиплицированной картинки с поворотом и масштабом
//!                        (билинейная фильтрация, фиксированная точка 16.16);
//!  * `mp_resize_area`  — уменьшение с усреднением по площади (качественные миниатюры);
//!  * `mp_premultiply`  — перевод BGRA в премультиплицированный вид.
//!
//! Без стандартной библиотеки (`no_std`): никаких аллокаций и рантайма,
//! библиотека просто вшивается в mini_pet.exe. Математика (sin/cos/floor)
//! берётся из C-рантайма, с которым и так линкуется программа.

#![no_std]

use core::panic::PanicInfo;

#[panic_handler]
fn panic(_: &PanicInfo) -> ! {
    loop {}
}

extern "C" {
    fn sin(x: f64) -> f64;
    fn cos(x: f64) -> f64;
    fn floor(x: f64) -> f64;
    fn ceil(x: f64) -> f64;
}

/// То же, что `Bitmap32` в C: пиксели 0xAARRGGBB.
#[repr(C)]
pub struct Bitmap32 {
    pub w: i32,
    pub h: i32,
    pub px: *mut u32,
}

#[inline(always)]
fn pm_scale(p: u32, k: u32) -> u32 {
    let rb = (((p & 0x00FF_00FF) * k) >> 8) & 0x00FF_00FF;
    let ag = (((p >> 8) & 0x00FF_00FF) * k) & 0xFF00_FF00;
    rb | ag
}

#[inline(always)]
fn pm_lerp(a: u32, b: u32, f: u32) -> u32 {
    let rb = ((((a & 0x00FF_00FF) * (256 - f)) + ((b & 0x00FF_00FF) * f)) >> 8) & 0x00FF_00FF;
    let ag = ((((a >> 8) & 0x00FF_00FF) * (256 - f)) + (((b >> 8) & 0x00FF_00FF) * f)) & 0xFF00_FF00;
    rb | ag
}

#[inline(always)]
fn pm_over(d: &mut u32, s: u32) {
    let sa = s >> 24;
    if sa == 0 {
        return;
    }
    if sa == 255 {
        *d = s;
        return;
    }
    *d = s.wrapping_add(pm_scale(*d, 256 - sa));
}

#[inline(always)]
fn imax(a: i32, b: i32) -> i32 { if a > b { a } else { b } }
#[inline(always)]
fn imin(a: i32, b: i32) -> i32 { if a < b { a } else { b } }
#[inline(always)]
fn fabs(x: f64) -> f64 { if x < 0.0 { -x } else { x } }

/// Премультипликация: n пикселей по адресу px.
#[no_mangle]
pub unsafe extern "C" fn mp_premultiply(px: *mut u32, n: usize) {
    if px.is_null() {
        return;
    }
    let s = core::slice::from_raw_parts_mut(px, n);
    for p in s.iter_mut() {
        let v = *p;
        let a = v >> 24;
        if a == 255 {
            continue;
        }
        if a == 0 {
            *p = 0;
            continue;
        }
        *p = (a << 24)
            | (((((v >> 16) & 255) * a + 127) / 255) << 16)
            | (((((v >> 8) & 255) * a + 127) / 255) << 8)
            | (((v & 255) * a + 127) / 255);
    }
}

/// Вывод премультиплицированной картинки `s` в буфер `dst` (dw×dh)
/// с поворотом `ang`, масштабом (sx, sy) и прозрачностью alpha (0..256).
/// (spx, spy) — опорная точка в исходнике, (dpx, dpy) — куда она попадает.
#[no_mangle]
pub unsafe extern "C" fn mp_blit_pm(
    dst: *mut u32, dw: i32, dh: i32, s: *const Bitmap32,
    spx: f64, spy: f64, dpx: f64, dpy: f64,
    ang: f64, mut sx: f64, mut sy: f64, alpha: u32,
) {
    if dst.is_null() || s.is_null() {
        return;
    }
    let s = &*s;
    if s.px.is_null() || s.w < 1 || s.h < 1 || alpha == 0 || dw < 1 || dh < 1 {
        return;
    }
    if fabs(sx) < 0.01 { sx = if sx < 0.0 { -0.01 } else { 0.01 }; }
    if fabs(sy) < 0.01 { sy = 0.01; }

    let (sw, sh) = (s.w, s.h);
    let src = core::slice::from_raw_parts(s.px as *const u32, (sw as usize) * (sh as usize));
    let out = core::slice::from_raw_parts_mut(dst, (dw as usize) * (dh as usize));

    // быстрый путь: без поворота и масштаба
    if ang == 0.0 && sx == 1.0 && sy == 1.0 {
        let ox = floor(dpx - spx + 0.5) as i32;
        let oy = floor(dpy - spy + 0.5) as i32;
        let (y0, y1) = (imax(0, oy), imin(dh, oy + sh));
        let (x0, x1) = (imax(0, ox), imin(dw, ox + sw));
        if x1 <= x0 { return; }
        for y in y0..y1 {
            let sr = ((y - oy) * sw + (x0 - ox)) as usize;
            let dr = (y * dw + x0) as usize;
            let n = (x1 - x0) as usize;
            let srow = &src[sr..sr + n];
            let drow = &mut out[dr..dr + n];
            if alpha >= 256 {
                for (d, &p) in drow.iter_mut().zip(srow) { pm_over(d, p); }
            } else {
                for (d, &p) in drow.iter_mut().zip(srow) { pm_over(d, pm_scale(p, alpha)); }
            }
        }
        return;
    }

    let (ca, sa) = (cos(ang), sin(ang));
    let xs = [-spx, sw as f64 - spx, sw as f64 - spx, -spx];
    let ys = [-spy, -spy, sh as f64 - spy, sh as f64 - spy];
    let (mut minx, mut maxx, mut miny, mut maxy) = (1e18f64, -1e18f64, 1e18f64, -1e18f64);
    for i in 0..4 {
        let (x, y) = (xs[i] * sx, ys[i] * sy);
        let (xx, yy) = (x * ca - y * sa, x * sa + y * ca);
        if xx < minx { minx = xx; }
        if xx > maxx { maxx = xx; }
        if yy < miny { miny = yy; }
        if yy > maxy { maxy = yy; }
    }
    let x0 = imax(0, floor(dpx + minx) as i32 - 1);
    let x1 = imin(dw, ceil(dpx + maxx) as i32 + 1);
    let y0 = imax(0, floor(dpy + miny) as i32 - 1);
    let y1 = imin(dh, ceil(dpy + maxy) as i32 + 1);
    if x1 <= x0 || y1 <= y0 {
        return;
    }

    let (dux, dvx) = (ca / sx, -sa / sy);
    let (duy, dvy) = (sa / sx, ca / sy);
    let du = (dux * 65536.0) as i32;
    let dv = (dvx * 65536.0) as i32;
    let swu = sw as usize;

    for y in y0..y1 {
        let ox = x0 as f64 + 0.5 - dpx;
        let oy = y as f64 + 0.5 - dpy;
        let u = ox * dux + oy * duy + spx - 0.5;
        let v = ox * dvx + oy * dvy + spy - 0.5;
        let mut uu = floor(u * 65536.0) as i32;
        let mut vv = floor(v * 65536.0) as i32;
        let row = (y * dw) as usize;
        for x in x0..x1 {
            let (iu, iv) = (uu >> 16, vv >> 16);
            if iu >= -1 && iv >= -1 && iu < sw && iv < sh {
                let fx = ((uu as u32) >> 8) & 255;
                let fy = ((vv as u32) >> 8) & 255;
                let (in0, in1) = (iv >= 0, iv + 1 < sh);
                let (ix0, ix1) = (iu >= 0, iu + 1 < sw);
                let (mut p00, mut p10, mut p01, mut p11) = (0u32, 0u32, 0u32, 0u32);
                if in0 {
                    let r0 = iv as usize * swu;
                    if ix0 { p00 = *src.get_unchecked(r0 + iu as usize); }
                    if ix1 { p10 = *src.get_unchecked(r0 + iu as usize + 1); }
                }
                if in1 {
                    let r1 = (iv + 1) as usize * swu;
                    if ix0 { p01 = *src.get_unchecked(r1 + iu as usize); }
                    if ix1 { p11 = *src.get_unchecked(r1 + iu as usize + 1); }
                }
                if (p00 | p10 | p01 | p11) != 0 {
                    let mut c = pm_lerp(pm_lerp(p00, p10, fx), pm_lerp(p01, p11, fx), fy);
                    if alpha < 256 { c = pm_scale(c, alpha); }
                    pm_over(out.get_unchecked_mut(row + x as usize), c);
                }
            }
            uu = uu.wrapping_add(du);
            vv = vv.wrapping_add(dv);
        }
    }
}

#[inline(always)]
fn clamp255(v: f64) -> u32 {
    if v <= 0.0 { 0 } else if v >= 255.0 { 255 } else { v as u32 }
}

/// Уменьшение `src` (sw×sh, НЕ премультиплицированный) до dw×dh с усреднением
/// по площади. `tmp` — рабочий буфер на dw*sh*4 float, выделяет вызывающий.
#[no_mangle]
pub unsafe extern "C" fn mp_resize_area(
    src: *const u32, sw: i32, sh: i32,
    dst: *mut u32, dw: i32, dh: i32,
    tmp: *mut f32,
) {
    if src.is_null() || dst.is_null() || tmp.is_null() || sw < 1 || sh < 1 || dw < 1 || dh < 1 {
        return;
    }
    let (swu, dwu) = (sw as usize, dw as usize);
    let src = core::slice::from_raw_parts(src, swu * sh as usize);
    let out = core::slice::from_raw_parts_mut(dst, dwu * dh as usize);
    let tmp = core::slice::from_raw_parts_mut(tmp, 4 * dwu * sh as usize);

    // проход по горизонтали
    let kx = sw as f64 / dw as f64;
    for y in 0..sh as usize {
        let row = &src[y * swu..(y + 1) * swu];
        for x in 0..dwu {
            let a0 = x as f64 * kx;
            let a1 = a0 + kx;
            let i0 = imax(floor(a0) as i32, 0);
            let i1 = imin(ceil(a1) as i32 - 1, sw - 1);
            let (mut r, mut g, mut b, mut a, mut ws) = (0f64, 0f64, 0f64, 0f64, 0f64);
            for i in i0..=i1 {
                let l = if (i as f64) > a0 { i as f64 } else { a0 };
                let rr = if ((i + 1) as f64) < a1 { (i + 1) as f64 } else { a1 };
                let w = rr - l;
                if w <= 0.0 { continue; }
                let p = row[i as usize];
                let pa = ((p >> 24) & 255) as f64 / 255.0;
                r += ((p >> 16) & 255) as f64 * pa * w;
                g += ((p >> 8) & 255) as f64 * pa * w;
                b += (p & 255) as f64 * pa * w;
                a += pa * w;
                ws += w;
            }
            let o = (y * dwu + x) * 4;
            if ws <= 0.0 {
                tmp[o] = 0.0; tmp[o + 1] = 0.0; tmp[o + 2] = 0.0; tmp[o + 3] = 0.0;
            } else {
                tmp[o] = (r / ws) as f32; tmp[o + 1] = (g / ws) as f32;
                tmp[o + 2] = (b / ws) as f32; tmp[o + 3] = (a / ws) as f32;
            }
        }
    }

    // проход по вертикали
    let ky = sh as f64 / dh as f64;
    for y in 0..dh as usize {
        let b0 = y as f64 * ky;
        let b1 = b0 + ky;
        let j0 = imax(floor(b0) as i32, 0);
        let j1 = imin(ceil(b1) as i32 - 1, sh - 1);
        for x in 0..dwu {
            let (mut r, mut g, mut b, mut a, mut ws) = (0f64, 0f64, 0f64, 0f64, 0f64);
            for j in j0..=j1 {
                let u = if (j as f64) > b0 { j as f64 } else { b0 };
                let v = if ((j + 1) as f64) < b1 { (j + 1) as f64 } else { b1 };
                let w = v - u;
                if w <= 0.0 { continue; }
                let p = (j as usize * dwu + x) * 4;
                r += tmp[p] as f64 * w;
                g += tmp[p + 1] as f64 * w;
                b += tmp[p + 2] as f64 * w;
                a += tmp[p + 3] as f64 * w;
                ws += w;
            }
            let idx = y * dwu + x;
            if ws <= 0.0 || a <= 0.0 {
                out[idx] = 0;
                continue;
            }
            let ia = a / ws;
            out[idx] = (clamp255(ia * 255.0 + 0.5) << 24)
                | (clamp255((r / ws) / ia + 0.5) << 16)
                | (clamp255((g / ws) / ia + 0.5) << 8)
                | clamp255((b / ws) / ia + 0.5);
        }
    }
}
