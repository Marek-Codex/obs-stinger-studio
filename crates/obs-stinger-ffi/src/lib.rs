//! C ABI bridge exposing `stinger-core` to the C++17 OBS plugin and Qt6 Studio Editor.

use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::ptr;
use std::slice;
use stinger_core::{
    audio_mix_gains, builtin_presets, encode_wav_pcm16, render_preview_rgba, synthesize_sfx_pcm,
    FrameUniforms, StingerRecipe,
};

fn read_cstr(ptr: *const c_char) -> Option<&'static str> {
    if ptr.is_null() {
        return None;
    }
    unsafe { CStr::from_ptr(ptr).to_str().ok() }
}

fn into_cstr(s: String) -> *mut c_char {
    CString::new(s).unwrap_or_default().into_raw()
}

fn into_boxed_bytes(mut v: Vec<u8>, out_len: *mut usize) -> *mut u8 {
    if !out_len.is_null() {
        unsafe {
            *out_len = v.len();
        }
    }
    let ptr = v.as_mut_ptr();
    std::mem::forget(v);
    ptr
}

/// # Safety
/// `ptr` must be null or previously returned by this library via `CString::into_raw`.
#[no_mangle]
pub unsafe extern "C" fn stinger_free_string(ptr: *mut c_char) {
    if !ptr.is_null() {
        unsafe {
            drop(CString::from_raw(ptr));
        }
    }
}

/// # Safety
/// `ptr`/`len` must be null or previously returned by this library with exact capacity `len`.
#[no_mangle]
pub unsafe extern "C" fn stinger_free_bytes(ptr: *mut u8, len: usize) {
    if !ptr.is_null() && len > 0 {
        unsafe {
            drop(Vec::from_raw_parts(ptr, len, len));
        }
    }
}

/// # Safety
/// `ptr`/`floats` must be null or previously returned by `stinger_synthesize_sfx_pcm`.
#[no_mangle]
pub unsafe extern "C" fn stinger_free_pcm(ptr: *mut f32, floats: usize) {
    if !ptr.is_null() && floats > 0 {
        unsafe {
            drop(Vec::from_raw_parts(ptr, floats, floats));
        }
    }
}

#[no_mangle]
pub extern "C" fn stinger_presets_json() -> *mut c_char {
    let json = serde_json::to_string(&builtin_presets()).unwrap_or_else(|_| "[]".to_string());
    into_cstr(json)
}

#[no_mangle]
pub extern "C" fn stinger_default_recipe_json() -> *mut c_char {
    into_cstr(StingerRecipe::default().to_json())
}

/// # Safety
/// `recipe_json` must be null or a valid NUL-terminated UTF-8 C string.
#[no_mangle]
pub unsafe extern "C" fn stinger_validate_recipe_json(recipe_json: *const c_char) -> *mut c_char {
    let raw = read_cstr(recipe_json).unwrap_or("{}");
    into_cstr(StingerRecipe::from_json_lossy(raw).to_json())
}

/// # Safety
/// `recipe_json` must be null or a valid C string; `out` must be null or writable.
#[no_mangle]
pub unsafe extern "C" fn stinger_compute_uniforms(
    recipe_json: *const c_char,
    t: f32,
    duration_ms: u32,
    out: *mut FrameUniforms,
) -> bool {
    if out.is_null() {
        return false;
    }
    let raw = read_cstr(recipe_json).unwrap_or("{}");
    let recipe = StingerRecipe::from_json_lossy(raw);
    let uniforms = FrameUniforms::compute(&recipe, t, duration_ms);
    unsafe {
        ptr::write(out, uniforms);
    }
    true
}

/// # Safety
/// `recipe_json` must be null or a valid C string; `out_a`/`out_b` must be null or writable.
#[no_mangle]
pub unsafe extern "C" fn stinger_audio_mix_gains(
    recipe_json: *const c_char,
    t: f32,
    out_a: *mut f32,
    out_b: *mut f32,
) {
    let raw = read_cstr(recipe_json).unwrap_or("{}");
    let recipe = StingerRecipe::from_json_lossy(raw);
    let (a, b) = audio_mix_gains(recipe.audio_fade_mode, t, recipe.cut_point);
    unsafe {
        if !out_a.is_null() {
            *out_a = a;
        }
        if !out_b.is_null() {
            *out_b = b;
        }
    }
}

/// # Safety
/// `recipe_json` must be null or a valid C string; `out_frames` must be null or writable.
#[no_mangle]
pub unsafe extern "C" fn stinger_synthesize_sfx_pcm(
    recipe_json: *const c_char,
    duration_ms: u32,
    sample_rate: u32,
    out_frames: *mut usize,
) -> *mut f32 {
    let raw = read_cstr(recipe_json).unwrap_or("{}");
    let recipe = StingerRecipe::from_json_lossy(raw);
    let mut pcm = synthesize_sfx_pcm(&recipe, duration_ms, sample_rate);
    pcm.shrink_to_fit();
    let frames = pcm.len() / 2;
    if !out_frames.is_null() {
        unsafe {
            *out_frames = frames;
        }
    }
    if pcm.is_empty() {
        return ptr::null_mut();
    }
    let ptr = pcm.as_mut_ptr();
    std::mem::forget(pcm);
    ptr
}

/// # Safety
/// `recipe_json` must be null or a valid C string; `out_len` must be null or writable.
#[no_mangle]
pub unsafe extern "C" fn stinger_synthesize_sfx_wav(
    recipe_json: *const c_char,
    duration_ms: u32,
    out_len: *mut usize,
) -> *mut u8 {
    let raw = read_cstr(recipe_json).unwrap_or("{}");
    let recipe = StingerRecipe::from_json_lossy(raw);
    let pcm = synthesize_sfx_pcm(&recipe, duration_ms, 48_000);
    let mut wav = encode_wav_pcm16(&pcm, 48_000);
    wav.shrink_to_fit();
    into_boxed_bytes(wav, out_len)
}

/// # Safety
/// `out_rgba` must hold `width * height * 4` writable bytes; `brand_rgba` (if non-null) must hold `brand_w * brand_h * 4` readable bytes.
#[no_mangle]
pub unsafe extern "C" fn stinger_render_preview_rgba(
    recipe_json: *const c_char,
    t: f32,
    width: u32,
    height: u32,
    brand_rgba: *const u8,
    brand_w: u32,
    brand_h: u32,
    out_rgba: *mut u8,
) {
    if out_rgba.is_null() || width == 0 || height == 0 {
        return;
    }
    let raw = read_cstr(recipe_json).unwrap_or("{}");
    let recipe = StingerRecipe::from_json_lossy(raw);
    let out_len = (width as usize)
        .saturating_mul(height as usize)
        .saturating_mul(4);
    let out_slice = unsafe { slice::from_raw_parts_mut(out_rgba, out_len) };

    let brand_slice = if !brand_rgba.is_null() && brand_w > 0 && brand_h > 0 {
        let blen = (brand_w as usize)
            .saturating_mul(brand_h as usize)
            .saturating_mul(4);
        Some(unsafe { slice::from_raw_parts(brand_rgba, blen) })
    } else {
        None
    };

    render_preview_rgba(
        &recipe,
        t,
        width,
        height,
        brand_slice,
        brand_w,
        brand_h,
        out_slice,
    );
}
