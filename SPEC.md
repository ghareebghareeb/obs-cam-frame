# برومبت تنفيذ: بلجن OBS لتأطير الكاميرا (Camera Frame)

> **طريقة الاستخدام:** احفظ الملف دا باسم `SPEC.md` في فولدر فاضي، وافتح Claude Code جواه، وقوله:
> `اقرا SPEC.md ونفّذ المرحلة صفر بس، وبعدين وقّف واستنى مني موافقة قبل ما تكمل.`

---

## 0. السياق

انت هتبني بلجن لـ OBS Studio بيضيف **video filter** بيأطّر أي سورس (كاميرا، شير شاشة، صورة) بشكل هندسي مع ظل وإطار — زي ما بتعمل في CSS بـ `border-radius` و `box-shadow`، بس على الـ GPU جوه OBS.

المطوّر اللي بيشتغل معاك خلفيته **backend (PHP/Laravel/Python)** ومش كاتب C من فترة، وخالص ماكتبش شيدرز قبل كدا. يعني:

- اشرح كل قرار معماري بجملة أو اتنين قبل ما تكتب الكود
- الكود يبقى فيه كومنتات على الأجزاء اللي مش بديهية (خصوصاً الشيدر والـ graphics API)
- لو فيه طريقتين للتنفيذ، قول الفرق واختار واحدة وبرّر
- **متفترضش** — لو حاجة في الـ spec دي ناقصة أو متناقضة، اسأل قبل ما تكتب

---

## 1. البيئة المستهدفة

| البند | القيمة |
|---|---|
| جهاز التطوير | macOS على Apple Silicon (M1 Pro) |
| OBS المستهدف | 31.x كحد أدنى، ولازم يشتغل على 32.x |
| الأنظمة النهائية | macOS (أولوية) → Windows → Linux |
| اللغة | C (مش C++) للـ plugin، HLSL لملف `.effect` |
| البناء | CMake + Ninja |
| الأساس | `github.com/obsproject/obs-plugintemplate` |

**مهم:** ابدأ من الـ template الرسمي، متبنيش CMakeLists من الصفر. نزّله وعدّل `buildspec.json`.

قيم `buildspec.json`:
```
name:        obs-cam-frame
displayName: Camera Frame
version:     0.1.0
bundleId:    school.ghareeb.obs-cam-frame
author:      Ghareeb
website:     https://ghareeb.school
```

---

## 2. القرارات المعمارية (متغيّرهاش من غير ما تسأل)

1. **فلتر، مش سورس.** استخدم `.type = OBS_SOURCE_TYPE_FILTER` و
   `.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB`.
   السبب: كدا يشتغل على أي سورس من غير كود إضافي ويعلن إن مسار الرسم واعي بـ sRGB.

2. **رسم يدوي، مش `obs_source_process_filter_begin`.** لإننا محتاجين نرسم **بره** حدود السورس (علشان الظل ميتقصش). هنرسم السورس جوه `gs_texrender_t` بحجمه الطبيعي، وبعدين نرسم الـ texture دي على quad أكبر بالشيدر بتاعنا.

3. **كل الأشكال والظل والإطار من SDF واحد.** مش هنعمل blur pass للظل — هنستخدم Signed Distance Function ونطلّع منها الماسك والإطار والظل بمعادلة واحدة. السبب: تكلفة ثابتة على الـ GPU مهما كبر البلور، و anti-aliasing مجاني.

4. **الشكل عن طريق superellipse بدل قايمة أشكال.** المعادلة `pow(|x/a|,n) + pow(|y/b|,n) = 1`:
   - `n = 2` → بيضاوي / دايرة
   - `n = 4` → squircle (زي أيقونات iOS)
   - `n ≥ 16` → مستطيل تقريباً

   بس **كمان** لازم يكون فيه corner radius مستقل لكل ركن للمستطيل. الـ dropdown فيه أربع أشكال:
   `Rounded Rect` (بـ 4 radii)، و`Rounded Square` (مربع بـ 4 radii)، و`Circle`،
   و`Superellipse` (بـ slider واحد `n`) — وكل شكل بيظهر إعداداته المناسبة بس.

5. **الوحدات بالبكسل مش نسبة.** كل المسافات (radius, border, shadow) بالبكسل بالنسبة لأبعاد السورس الأصلية. سبب: أسهل في الفهم وأدق. (بس سيب TODO لإضافة وضع نسبي بعدين.)

---

## 3. نطاق المرحلة الأولى — **دي بس اللي هننفّذها دلوقتي**

✅ داخل النطاق:
- الشكل: Rounded Rect + Rounded Square + Circle + Superellipse
- Border: سُمك + لون + alpha
- Drop shadow: offset X/Y + blur + spread + لون + alpha
- Zoom & Pan جوه الشكل (scale + offset)
- حساب padding أوتوماتيك علشان الظل ميتقصش
- ملفات locale: `en-US.ini` و `ar-SA.ini`

❌ **بره النطاق — متعملهاش دلوقتي حتى لو سهلة:**
- Inner shadow، Glow، Gradient border
- Presets / import-export
- Hotkeys
- التفاعل مع الصوت
- Animations
- Gaussian blur للظل اللي بيتبع الـ alpha

لو خلصت المرحلة الأولى بدري، **وقّف واسأل** بدل ما تبدأ في اللي بعدها.

---

## 4. الإعدادات (Properties) بالتفصيل

استخدم الأسماء دي بالظبط في `obs_data_t` علشان الـ settings تفضل متوافقة بعدين.

### مجموعة الشكل
| المفتاح | النوع | المدى | الافتراضي | التسمية (ar) |
|---|---|---|---|---|
| `shape_type` | list (int) | 0=Rounded Rect, 1=Superellipse, 2=Circle, 3=Rounded Square | 0 | نوع الشكل |
| `radius_tl` | float slider | 0–1000 | 24 | الركن العلوي الشمال |
| `radius_tr` | float slider | 0–1000 | 24 | الركن العلوي اليمين |
| `radius_br` | float slider | 0–1000 | 24 | الركن السفلي اليمين |
| `radius_bl` | float slider | 0–1000 | 24 | الركن السفلي الشمال |
| `radius_link` | bool | — | true | ربط كل الأركان |
| `super_n` | float slider | 2.0–20.0, step 0.1 | 4.0 | استدارة الشكل |
| `shape_w` | float slider | 0–100 (%) | 100 | عرض الشكل |
| `shape_h` | float slider | 0–100 (%) | 100 | ارتفاع الشكل |
| `shape_size` | float slider | 0–100 (%) | 100 | حجم الدائرة أو المربع |

> لما `radius_link = true`، تحريك `radius_tl` يحرّك الأربعة، والتلاتة التانيين يتخفوا. استخدم `obs_property_set_modified_callback`.

### مجموعة الإطار
| المفتاح | النوع | المدى | الافتراضي |
|---|---|---|---|
| `border_enabled` | bool | — | false |
| `border_width` | float slider | 0–100 | 4 |
| `border_color` | color_alpha | — | `0xFFFFFFFF` |

### مجموعة الظل
| المفتاح | النوع | المدى | الافتراضي |
|---|---|---|---|
| `shadow_enabled` | bool | — | true |
| `shadow_offset_x` | float slider | −200 … 200 | 0 |
| `shadow_offset_y` | float slider | −200 … 200 | 12 |
| `shadow_blur` | float slider | 0–200 | 24 |
| `shadow_spread` | float slider | −50 … 50 | 0 |
| `shadow_color` | color_alpha | — | `0x99000000` |

### مجموعة الصورة جوه الشكل
| المفتاح | النوع | المدى | الافتراضي |
|---|---|---|---|
| `zoom` | float slider | 100–400 (%) | 100 |
| `pan_x` | float slider | −100 … 100 (%) | 0 |
| `pan_y` | float slider | −100 … 100 (%) | 0 |

كل مجموعة تتحط في `obs_properties_create_group(...)` بـ `OBS_GROUP_CHECKABLE` للظل والإطار، و `OBS_GROUP_NORMAL` للباقي.

---

## 5. الرسم — التنفيذ خطوة بخطوة

### 5.1 حساب الـ padding

```c
static float calc_padding(struct cam_frame *f)
{
    float pad = 0.0f;
    if (f->shadow_enabled) {
        float reach = f->shadow_blur + fmaxf(f->shadow_spread, 0.0f);
        pad = fmaxf(reach + fabsf(f->shadow_offset_x),
                    reach + fabsf(f->shadow_offset_y));
    }
    if (f->border_enabled)
        pad = fmaxf(pad, f->border_width);
    return ceilf(pad) + 2.0f;   // 2px أمان لل anti-aliasing
}
```

`get_width` و `get_height` بيرجّعوا `base + 2*pad`. لازم يكونوا **رخاص جداً** لإنهم بيتنادوا كل فريم — احسب `pad` في `update()` وخزّنها في الـ struct، متحسبهاش هنا.

### 5.2 دالة الرسم

```c
static void cam_frame_render(void *data, gs_effect_t *unused)
{
    UNUSED_PARAMETER(unused);
    struct cam_frame *f = data;
    obs_source_t *target = obs_filter_get_target(f->context);
    obs_source_t *parent = obs_filter_get_parent(f->context);

    if (!target || !parent || !f->effect) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    uint32_t w = obs_source_get_base_width(target);
    uint32_t h = obs_source_get_base_height(target);
    if (w == 0 || h == 0) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    // (1) ارسم السورس جوه texture منفصلة بحجمه الطبيعي
    gs_texrender_reset(f->texrender);
    if (!gs_texrender_begin(f->texrender, w, h)) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    struct vec4 clear_color;
    vec4_zero(&clear_color);
    gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
    gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);

    gs_blend_state_push();
    gs_reset_blend_state();
    gs_enable_blending(true);
    gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA,
                               GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

    uint32_t flags = obs_source_get_output_flags(target);
    bool custom = (flags & OBS_SOURCE_CUSTOM_DRAW) != 0;
    bool async = (flags & OBS_SOURCE_ASYNC) != 0;
    if (target == parent && !custom && !async)
        obs_source_default_render(target);
    else
        obs_source_video_render(target);
    gs_blend_state_pop();

    gs_texrender_end(f->texrender);

    // (2) مرّر الـ uniforms
    // (3) ارسم على quad أكبر بمقدار 2*pad
    // while (gs_effect_loop(f->effect, "Draw"))
    //     gs_draw_sprite(NULL, 0, w + 2*pad, h + 2*pad);
}
```

كمّل النقط (2) و (3). كل `gs_eparam_t*` يتجاب **مرة واحدة** في `create()` ويتخزن في الـ struct، مش كل فريم.

### 5.3 الشيدر

الملف: `data/effects/cam_frame.effect` — يتحمّل بـ `obs_module_file("effects/cam_frame.effect")` وبعدين `gs_effect_create_from_file()`.

المطلوب فيه:

```hlsl
// SDF لمستطيل بأركان مستديرة مختلفة
float sd_round_box(float2 p, float2 b, float4 r)
{
    r.xy = (p.x > 0.0) ? r.xy : r.zw;
    r.x  = (p.y > 0.0) ? r.x  : r.y;
    float2 q = abs(p) - b + r.x;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r.x;
}

// تقريب مسافة للـ superellipse
float sd_superellipse(float2 p, float2 b, float n)
{
    float2 q = abs(p) / b;
    float v = pow(pow(q.x, n) + pow(q.y, n), 1.0 / n);
    return (v - 1.0) * min(b.x, b.y);   // تحويل تقريبي لوحدة البكسل
}
```

والـ pixel shader بيعمل:

1. يحوّل `uv` لإحداثيات بكسل بالنسبة لمركز الـ quad
2. يحسب `d` من الـ SDF المناسب حسب `shape_type`
3. `mask = 1.0 - smoothstep(-1.0, 1.0, d)` ← الشكل مع anti-alias
4. `d_shadow = sdf(p - shadow_offset, half_size + shadow_spread, ...)`
   `shadow_a = (1.0 - smoothstep(-shadow_blur, shadow_blur, d_shadow)) * (1.0 - mask)`
5. `border_a = mask * smoothstep(-1.0, 1.0, d + border_width)`
6. يجيب لون الكاميرا: يشيل الـ padding من الـ UV، وبعدين يطبّق الـ zoom/pan:
   ```
   uv_src = (px - pad) / (size - 2*pad);
   uv_src = (uv_src - 0.5) / zoom + 0.5 + float2(pan_x, pan_y);
   ```
   ولو `uv_src` بره `[0,1]` رجّع شفاف (متكررش الحواف).
7. يركّب: الظل تحت → الإطار فوقه → صورة الكاميرا فوق الكل

**تحذيرات لازم تتعامل معاها في الشيدر:**
- OBS في مسارات كتير بيشتغل بـ **premultiplied alpha**. اضبط الـ blend يدوي بـ `gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA)` وطلّع الألوان مضروبة في الـ alpha من الشيدر. لو الظل طلع بحواف رمادية/سودا غلط، دي المشكلة.
- الـ sampler لازم يكون `Filter = Linear; AddressU = Clamp; AddressV = Clamp;`
- `radii` لازم تتلجم (clamp) بحيث ماتزيدش عن `min(half_w, half_h)`، وإلا الشكل هيتكسّر.
- خلي بالك من الـ sRGB — استخدم `gs_enable_framebuffer_srgb()` مع `gs_get_linear_srgb()` وارجّع الحالة بعد الرسم.

---

## 6. إدارة الموارد

```c
static void cam_frame_destroy(void *data)
{
    struct cam_frame *f = data;
    obs_enter_graphics();              // ⚠️ إجباري
    gs_texrender_destroy(f->texrender);
    gs_effect_destroy(f->effect);
    obs_leave_graphics();
    bfree(f);
}
```

أي `gs_*_destroy` أو `gs_*_create` بره دالة الرسم **لازم** يتلفّ في `obs_enter_graphics()` / `obs_leave_graphics()`. دا سبب شائع جداً لكراش OBS عند إغلاقه.

---

## 7. الملفات المتوقعة

```
obs-cam-frame/
├── CMakeLists.txt              (من الـ template، معدّل)
├── buildspec.json
├── SPEC.md                     (الملف دا)
├── README.md                   (اكتبه في الآخر)
├── src/
│   ├── plugin-main.c           (obs_module_load + تسجيل الفلتر)
│   ├── cam-frame-filter.c      (كل منطق الفلتر)
│   └── cam-frame-filter.h
└── data/
    ├── effects/
    │   └── cam_frame.effect
    └── locale/
        ├── en-US.ini
        └── ar-SA.ini
```

---

## 8. طريقة الشغل — نفّذ بالترتيب دا وقّف عند كل checkpoint

### المرحلة صفر — البناء والتحميل
1. نزّل الـ template وظبّط `buildspec.json`
2. اعمل فلتر فاضي اسمه "Camera Frame" بيعدّي الصورة زي ما هي (pass-through)
3. ابنيه، وحطه في `~/Library/Application Support/obs-studio/plugins/`
4. **قول لي إزاي أتأكد إنه اتحمّل** (فين اللوج، وإيه السطر اللي أدوّر عليه)

⏸️ **وقّف هنا واستنى موافقة.**

### المرحلة الأولى — الشكل
5. `texrender` + الرسم اليدوي + الشيدر بالماسك بس (من غير ظل ولا إطار)
6. الـ properties بتاعة الشكل شغالة ومتغيّرة live

⏸️ **وقّف.**

### المرحلة التانية — الظل والإطار
7. حساب الـ padding + `get_width`/`get_height`
8. الظل والإطار في الشيدر
9. حل مشكلة الـ premultiplied alpha لو ظهرت

⏸️ **وقّف.**

### المرحلة التالتة — Zoom/Pan واللمسات الأخيرة
10. الـ zoom و pan
11. ملفات الـ locale
12. README فيه صور ومثال
13. GitHub Actions workflow يبني للتلات أنظمة

---

## 9. معايير القبول (Definition of Done)

الشغل مايتعتبرش خلص غير لما:

- [ ] الفلتر بيتحمّل على OBS 31 من غير warnings في اللوج
- [ ] تغيير أي slider بيتحدّث في البريفيو **فوراً** من غير lag
- [ ] الظل ظاهر **كامل** من غير قص عند حواف السورس
- [ ] حواف الشكل ناعمة (anti-aliased) من غير تسنين، حتى عند radius كبير
- [ ] الشكل شغال صح على سورس عمودي (1080×1920) وأفقي (1920×1080)
- [ ] `radius` أكبر من نص العرض مابيكسرش الشكل
- [ ] قفل OBS وهو الفلتر شغال مابيعملش كراش
- [ ] حذف الفلتر ورجوعه تاني مابيسربش ذاكرة
- [ ] بيشتغل على سورس فيه شفافية أصلاً (صورة PNG) من غير ما الشفافية تتلخبط
- [ ] استهلاك GPU إضافي أقل من ~1ms على M1 عند 1080p

---

## 10. قواعد عامة

- **كومِتات صغيرة ومتكررة** — كوميت بعد كل نقطة مرقّمة فوق، والرسالة بالإنجليزي
- **الكود والكومنتات بالإنجليزي**، النصوص اللي المستخدم بيشوفها في ملفات locale
- متضيفش dependencies — OBS API بس
- لو لقيت الـ OBS API اتغيّر عن اللي في الـ spec دي، **قول لي** وقترح البديل
- في آخر كل مرحلة، اديني **checklist اختبار يدوي** أعمله في OBS بنفسي
- لو اضطريت تاخد قرار مش موجود في الـ spec، اكتبه في `DECISIONS.md` بسطرين: إيه القرار وليه

---

## 11. مراجع مفيدة

- Plugin template: `https://github.com/obsproject/obs-plugintemplate`
- OBS plugin dev wiki: `https://github.com/obsproject/obs-studio/wiki/Getting-Started-With-OBS-Studio-Development`
- مرجع الـ graphics API: هيدرز OBS في `libobs/graphics/graphics.h`
- أمثلة SDF جاهزة: مقالات Inigo Quilez عن 2D distance functions
- بلجن شبيه للمقارنة (مش للنسخ): `github.com/FiniteSingularity/obs-advanced-masks`
