# Plan: GPUI-style hybrid UI for Walnut

Status: draft for review, 2026-12-02. Updated 2026-12-24 with learning materials and the web content notes.

Walnut gets an opt-in UI layer modeled on Zed's GPUI: retained application state, plus views that rebuild an
element tree each time they change. It is written in C++17 inside Walnut. Integrating GPUI itself was rejected: GPUI
owns the event loop, the window surface and the renderer, and cannot display external GPU textures, so it cannot
sit beside GLFW and SDL as another windowing backend.

## Goals and non-goals

Goals:

- GPUI's model in C++17:
  - retained app state that notifies when it changes
  - views that rebuild an element tree when they are dirty
  - flexbox layout
  - per-element state kept across frames by ID
  - redrawing only when needed
- Opt-in. Existing `Layer::OnUIRender` and ImGui code keep working unchanged.
- Works everywhere Walnut runs today: Vulkan, OpenGL and WebGPU, on GLFW and SDL, plus the browser builds.
- Retained UI and ImGui can be mixed in both directions.

Non-goals for now:

- A custom GPU renderer
- Replacing ImGui
- Complex text shaping (bidi, ligatures)
- Accessibility
- More than one OS window, beyond what ImGui viewports already give

## Milestones

### M0: Redraw on demand (Walnut core)

- Add `RedrawMode { Continuous, OnDemand }` to `ApplicationSpecification`. The default is `Continuous`, so existing
  apps behave as before.
- `Application::RequestRedraw()`, callable from any thread. It wakes the loop with `glfwPostEmptyEvent` or an SDL
  event registered for the purpose.
- The native loops wait for events (`glfwWaitEvents[Timeout]`, `SDL_WaitEvent[Timeout]`) instead of sleeping. The
  browser loop skips frames that are not due.
- A few frames are drawn after each event, and drawing continues while ImGui has unprocessed input. While a widget
  is hovered or active, frames are drawn on a timer so tooltips and the text cursor still work.
- Time spent waiting is excluded from the time step.
- Add `Application::Post(std::function<void()>)` to run work on the main thread. M1 needs it for async results.

Verify:

- A windowed test checks four things: no frames while idle, wake-up from another thread, `RequestRedraw()` from
  `OnUpdate` producing frames, and time steps that exclude waits.
- Run it on GLFW and SDL.
- Do a browser build.

### M1: State model (`Walnut/UI/Entity.h`, no rendering)

- `AppContext` owns all entities, stored by `EntityId`.
- `Entity<T>` is a strong, reference-counted handle. `WeakEntity<T>` is a weak one.
- `entity.Update(cx, [](T&, Context<T>&) {...})` and `entity.Read(cx)`. During an update, the value is taken out of
  storage (GPUI's "lease"). Updating an entity from inside its own update asserts.
- `Context<T>` provides `Notify()`, `Emit<E>(event)`, `Observe(other, cb)`, `Subscribe<E>(other, cb)` and
  `RequestAnimationFrame()`.
- Subscriptions are RAII handles: dropping one unsubscribes.
- Effects are queued. Notifications and events are delivered after the outermost update returns, in order, so
  callbacks never run in the middle of an update.
- Main thread only. Background work posts its results back with `Application::Post`.

Verify with windowless unit tests for:

- effect ordering
- nested updates
- releasing an entity while it is being observed
- unsubscribing from inside a callback
- an entity freed when its last strong handle goes away

### M2: Views and elements (`Walnut/UI/Element.h`, `Div.h`, `Text.h`, `Image.h`)

- A view is an `Entity<T>` where `T` has `AnyElement Render(Window&, Context<T>&)`.
- An element has three phases:
  - `RequestLayout` returns a layout node.
  - `Prepaint` computes final bounds and hit areas.
  - `Paint` emits primitives.
- `AnyElement` erases the element type and is move-only. A per-frame arena can come later.
- Builder API: `Div().Flex().Col().Gap(8).P(4).Bg(color).Rounded(4).Border(1, color).W(Px(200)).Grow().Child(...)`,
  plus `Text(str)` and `Img(texture)`.
- Element state: `.Id("name")` is hashed together with the parent's ID path. State is stored in the `Window`, keyed
  by ID and type. It is kept if the element was used this frame and dropped otherwise, the same way ImGui collects
  unused state. First uses are scroll offset, hover and press state.

Verify:

- Unit tests for element state surviving rebuilds and being collected.
- Unit tests for ID collision detection (assert in debug builds).

### M3: Layout (Yoga, pending decision)

- Map the style properties to Yoga nodes, reusing the node pool from frame to frame.
- Text is measured with ImGui's font (`CalcTextSizeA` with a wrap width) through a Yoga measure function, so measured
  text matches what gets drawn.

To check first:

- Yoga 3.x builds only as C++20 (MSVC 2019+, GCC 11+, Clang 14+). Checked on 2026-12-02 with ConanCenter's
  `yoga/3.2.0` (MIT) on Linux, GCC 11.4:
  - With the default `cppstd=gnu17` profile the recipe refuses to build: "Current cppstd (gnu17) is lower than the
    required C++ standard (20)".
  - With `-s "yoga/*:compiler.cppstd=20"` it builds, and a `-std=c++17` program that includes `<yoga/Yoga.h>` and
    links `yogacore` lays out a flex row correctly. So Walnut and its users can stay on C++17.
  - A Conan 2 recipe cannot set its dependencies' settings, so the override has to go into every profile and CI
    command line, and into the instructions for Walnut's users. Still to check: Emscripten, Android, Windows, macOS.
- vcpkg has a `yoga` port; check its version against the Walnut vcpkg baseline. vcpkg has no cppstd setting, so
  Yoga's own CMake picks C++20 there.
- Whether ImGui 1.92's lazily built font atlas can measure text without a renderer backend, which windowless tests
  need.

Verify with windowless tests for row/column, gap, padding, grow/shrink, fixed vs auto sizes, and wrapped text height.

### M4: Paint and input

Painting:

- Elements emit a `Scene`: quads with corner radii and borders, text runs, images, clip push/pop, and ImGui-hosted
  regions.
- The scene is translated into `ImDrawList` calls.
- Keeping a scene in between makes view caching (M6) and a native renderer (M8) possible later.

Input:

- Read from `ImGuiIO` (mouse, buttons, wheel, keys, characters). That covers both windowing libraries and the
  browser with no new platform code.
- Hit-testing uses the previous frame's hit areas, front to back, as GPUI does.
- Mouse events go through a capture phase and then a bubble phase.
- Handlers: `.OnClick(cx.Listener(&T::OnClick))`, `.OnMouseDown/Up/Move`, `.OnHover`, `.OnScroll`.

Focus:

- `FocusHandle` plus tab order and key routing to the focused element.
- Retained text input is deferred. Until then, ImGui's `InputText` is used through M5's interop.

Verify:

- Windowless dispatch tests that inject input with `io.AddMousePosEvent` and `AddMouseButtonEvent`.
- Pixel tests through `CaptureNextFrame` for quads, borders, rounding, clipping and text placement on all three
  graphics backends.

### M5: Hosting and ImGui interop

Retained views inside ImGui:

- `UI::ViewPanel("Title", view)`, called from any `OnUIRender`.
- It sizes the root to the window's content region and paints into that window's draw list.
- It reserves the area with an invisible item so ImGui and the retained UI do not both handle the same click.

Retained views as the whole window:

- `app.SetRootView(view)` replaces the dockspace with a full-window retained root.

ImGui inside retained views:

- `ImGuiElement(size, [] { ImGui::SliderFloat(...); })`.
- It gets bounds from layout, opens a child region there and runs the callback.
- Its size is either fixed or measured on the previous frame.

Verify:

- Pixel and input tests for both directions of nesting.
- Inside a hosted view, a click goes only to the topmost handler.

### M6: Redraw integration and caching

- `Notify()` marks the views that depend on that entity as dirty and calls `RequestRedraw()`.
- `.Cached()` views reuse their previous layout and scene slice when they are not dirty and their size has not
  changed.
- `RedrawMode::OnDemand` becomes the recommended setting for retained apps.

Verify:

- Count `Render` calls: a change in one view rebuilds only that view.
- An idle retained app draws no frames.

### M7: Example, documentation, packaging

- A WalnutApp example that combines a retained to-do list panel with an ImGui settings panel.
- A README section.
- Packaging (target layout pending decision):
  - A `with_ui` option in `conanfile.py`, the vcpkg manifest and port, and the CMake option `WALNUT_UI`.
  - Either a separate `walnut-ui` target that depends only on Walnut, ImGui and Yoga, so its unit tests need no
    GPU, or part of `walnut` itself.
  - CI runs the unit tests everywhere and the pixel tests under Xvfb.

### M8 (optional, later): Native scene renderer

- SDF quads, blurred shadows, rounded clipping and better text, implemented for each of Vulkan, OpenGL and WebGPU.
- Only if `ImDrawList` turns out to be the limit.

## Main risks

1. ImGui and retained input fighting over the same click when nested. This is the hardest part to get right. M5
   needs careful handling of `WantCaptureMouse` and the reserved item area.
2. Lifetimes without a borrow checker. In C++, the leasing and queued effects in M1 only work if they are enforced
   with debug asserts.
3. Yoga's C++20 build requirement on the Conan, vcpkg and Emscripten paths (see M3).
4. `ImDrawList` limits: no blurred shadows and only rectangular clipping, which caps how close to GPUI's look this
   can get before M8.

## Decisions

| # | Decision | Status |
|---|----------|--------|
| 1 | Layout engine: Yoga, or an in-house flexbox subset | Open: learning Yoga first (see References) |
| 2 | Packaging: separate optional `walnut-ui` target, or part of `walnut` | Open: decide later |
| 3 | The uncommitted M0 code in the working tree | Keep it as the M0 draft, verified against this plan later |

## M0 draft: what exists and what is left

As of 2026-12-02, the working tree has an uncommitted M0 draft, written before this plan:

- `Walnut/src/Walnut/Application.h`, `Application.cpp`, `ApplicationGLFW.cpp`, `ApplicationSDL.cpp`: `RedrawMode`,
  `RequestRedraw()`, the waiting loops and the browser frame skipping.
- `tests/redraw/` and its entry in `CMakeLists.txt`: the windowed test described under M0.

Verified so far, on Linux with Vulkan only:

- The GLFW and SDL builds compile without warnings or errors.
- All four CTest tests pass on both. The new test fails as expected when switched to `Continuous`.
- On SDL, some direct runs failed the idle check. Temporary logging showed key events (SDL `0x300`/`0x301`) reaching
  the focused test window from typing on the desktop, so the frames were correct. The test now documents this.

Not done yet:

- `Application::Post`.
- The browser build (the Emscripten branch of `ApplicationGLFW.cpp` `Run()` has not been compiled).
- OpenGL and WebGPU backends, Windows and macOS.
- A review of the draft against this plan.

## Web content (not planned)

The UI layer cannot render web pages, and neither can GPUI. Yoga only covers flexbox layout. A web page also needs:

- an HTML parser and DOM
- CSS parsing, selector matching and the cascade
- layout beyond flexbox: block, inline text flow, floats, tables, grid, positioning
- text shaping, images and web fonts
- JavaScript, which most real pages depend on
- networking

Showing web content in a Walnut app means embedding an engine that does this. The options, as researched on
2026-12-02:

| Option | What it handles | How it fits Walnut | Concerns |
|---|---|---|---|
| litehtml | HTML and CSS layout, including some flexbox. No JavaScript. | Closest fit. Its drawing callbacks (text, backgrounds, borders, images) map onto `ImDrawList`, so it works on every backend and in the browser build. | Not a full browser. Its README recommends it for simple use cases such as help pages or rich text. |
| Ultralight | WebKit-based HTML, CSS and JavaScript | Renders into a bitmap or through its GPU renderer, shown as a `Walnut::Image` | Free only for non-commercial use or companies under US$100K revenue. Commercial use by Rapyuta Robotics needs a paid license. |
| CEF (Chromium) | Everything, including JavaScript | Off-screen rendering gives a pixel buffer each frame, uploaded to a `Walnut::Image`. Recent versions reportedly share GPU textures on Linux through DMA-BUF (third-party sources only, not confirmed in CEF's documentation). | Adds hundreds of MB, has its own process model, and does not work in the browser build |
| Browser build only | The real browser | An HTML element or iframe placed over the canvas | Only works for the Emscripten target |

Which one fits depends on the content:

- Your own static content (help pages, reports, formatted text): litehtml, which sits well next to the UI layer.
- Arbitrary websites with JavaScript: CEF, or Ultralight if its license works.

Not added as a milestone until that is decided.

## References

### Yoga

Suggested order:

1. Learn flexbox first, since Yoga implements that model (see Flexbox below).
2. Try layouts without writing code in the playground on the Yoga home page.
3. Read About Yoga, Configuring Yoga, Laying out a Yoga tree and the Styling reference.
4. Read the two parts this plan relies on most: measure functions (text measured with ImGui's font, M3) and
   incremental layout (M6 caching).
5. Read the public C API in `yoga/Yoga.h` in the source repository.

Links:

- [Yoga home page and playground](https://www.yogalayout.dev/)
- [About Yoga](https://www.yogalayout.dev/docs/about-yoga)
- [Configuring Yoga](https://www.yogalayout.dev/docs/getting-started/configuring-yoga)
- [Laying out a Yoga tree](https://www.yogalayout.dev/docs/getting-started/laying-out-a-tree)
- [Styling reference](https://www.yogalayout.dev/docs/styling/)
- [Integrating with external layout systems (measure functions)](https://www.yogalayout.dev/docs/advanced/external-layout-systems)
- [Incremental layout](https://www.yogalayout.dev/docs/advanced/incremental-layout)
- [Announcing Yoga 3.0](https://www.yogalayout.dev/blog/announcing-yoga-3.0)
- [Source code (facebook/yoga)](https://github.com/facebook/yoga)
- [Releases](https://github.com/facebook/yoga/releases)
- [ConanCenter recipe](https://conan.io/center/recipes/yoga)

### Flexbox

The layout model Yoga implements. Start with Josh W. Comeau's guide; use CSS-Tricks as a reference afterwards.

- [Josh W. Comeau: An Interactive Guide to Flexbox](https://joshwcomeau.com/css/interactive-guide-to-flexbox/)
- [freeCodeCamp: The CSS Flexbox Handbook](https://www.freecodecamp.org/news/the-css-flexbox-handbook)
- [CSS-Tricks: A Complete Guide to Flexbox](https://css-tricks.com/snippets/css/a-guide-to-flexbox/)

### Web content engines

- litehtml:
  - [litehtml README (mirror of litehtml/litehtml)](https://github.com/Arkarit/litehtml)
  - [litehtml overview (DeepWiki)](https://deepwiki.com/litehtml/litehtml)
  - [litehtml flexbox render tests (Debian package)](https://sources.debian.org/data/main/l/litehtml/0.9-1/test/render/flex)
- Ultralight:
  - [Ultralight on GitHub](https://github.com/Ultralight-ux/Ultralight)
  - [Pro licensing announcement (2024)](https://ultralig.ht/blog/happy-2024-new-pro-licensing-and-console-support)
  - [Licensing summary (DeepWiki)](https://deepwiki.com/ultralight-ux/Ultralight/3.2-licensing)
- CEF:
  - [CEF: reimplement shared texture support for off-screen rendering](https://bitbucket.org/chromiumembedded/cef/pull-requests/285)
  - [Rust `cef` crate: off-screen texture import, including Linux DMA-BUF](https://docs.rs/crate/cef/latest/source/src/osr_texture_import/mod.rs)
  - [purego-cef2gtk: DMA-BUF frames from shared-texture rendering](https://pkg.go.dev/github.com/bnema/purego-cef2gtk@v0.5.1)
