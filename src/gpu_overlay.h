#pragma once
#include "core.h"
#include <deque>
#include <functional>
namespace fpv
{
using TimePoint = Time;
using EntityId = uint64_t;
struct WindowState
{
    uintptr_t hwnd{};
    int x{}, y{}, width{}, height{};
    unsigned dpi{96};
    bool focused{}, minimized{};
};
struct Color
{
    float r{}, g{}, b{}, a{1};
};
struct RenderLine
{
    EntityId entity{};
    float x1{}, y1{}, x2{}, y2{}, width{2};
    Color color;
    bool pose_dependent{}, skeleton{};
};
struct RenderText
{
    EntityId entity{};
    float x{}, y{};
    std::wstring text;
    Color color;
    bool centered{}, outlined{};
    float font_size{14};
    bool above{};
};
struct MenuPixels
{
    unsigned width{}, height{};
    std::string rgba;
};
using MenuPtr = std::shared_ptr<const MenuPixels>;
struct RenderFrame
{
    WindowState window;
    std::vector<RenderLine> lines;
    std::vector<RenderText> texts;
    double fov_radius{};
    MenuPtr menu;
    bool valid{};
    std::string rejection,snapshot_state;
    uint64_t generation{};
    TimePoint sampled_at{}, camera_at{};
    TimePoint display_sample_at{};
};
struct EspDisplaySample
{
    std::shared_ptr<const Snapshot> scene;
    Camera camera;
    Time at{};
    std::shared_ptr<const Snapshot> following_scene{};
    std::vector<std::shared_ptr<const Snapshot>> pose_candidates;
};
class EspFrameHistory
{
    std::deque<std::shared_ptr<const Snapshot>> scenes_;
    std::deque<CameraSample> cameras_;

  public:
    void clear();
    void update(std::shared_ptr<const Snapshot>, const CameraSample &);
    std::optional<EspDisplaySample> select(Time) const;
};
class EspPoseHistory
{
    struct Pose
    {
        std::shared_ptr<const Snapshot> source;
        const Entity *entity{};
    };
    std::shared_ptr<const Snapshot> latest_;
    std::map<Identity, Pose> poses_;

  public:
    void update(std::shared_ptr<const Snapshot>, Time);
    const Entity *recent(const Entity &, Time) const;
};
struct PresentationFence
{
};
struct SubmittedActorDiagnostics
{
    bool vehicle{}, last_skeleton{}, last_text{};
    uint64_t frames{}, root_inside{}, skeleton_frames{}, text_frames{}, skeleton_gaps{}, text_gaps{};
    uint64_t expired_owner{}, missing_pose{}, unqualified_pose_receipt{}, expired_pose_receipt{}, expired_bounds{};
    uint64_t missing_pose_gaps_with_recent_receipt{};
    TimePoint last_drawn_pose_receipt{};
    double distance_m{}, maximum_owner_age_ms{}, maximum_receipt_age_ms{}, maximum_content_age_ms{};
    std::map<unsigned, uint64_t> memory_lods;
};
struct CapacityHealth
{
    Time first_timeout{};unsigned timeouts{};
    bool timeout(Time now){
        if(first_timeout==Time{}||now<first_timeout||now-first_timeout>std::chrono::seconds(2)){
            first_timeout=now;timeouts=0;
        }
        return ++timeouts>=3;
    }
};
struct RendererDiagnostics
{
    std::map<std::string, uint64_t> invalid_reasons;
    std::map<std::string, uint64_t> hide_reasons;
    std::map<std::string, uint64_t> hide_details;
    std::map<std::string, uint64_t> rebuild_reasons;
    uint64_t selective_redraws{}, screen_only_submissions{};
    uint64_t presented{}, drawn{}, hidden{}, stale{}, invalid_frames{}, inactive_windows{}, geometry_mismatch{},
        device_errors{};
    unsigned feature_level{}, width{}, height{};
    uintptr_t overlay_hwnd{}, game_hwnd{};
    double render_ms{};
    uint64_t set_window_pos_calls{}, target_changes{}, generation_rejects{}, replay_rejects{};
    uint64_t device_generation{}, device_recoveries{}, buffer_releases{}, buffer_creations{}, dpi_messages{};
    uint64_t superseded_entity_rejects{};
    uint64_t restack_calls{};
    bool above_game{};
    uint64_t late_updates{}, reprojected_frames{};
    double camera_age_ms{}, projection_age_ms{}, aligned_view_age_ms{};
    double capacity_wait_ms{};
    uint64_t capacity_timeouts{};
    unsigned maximum_frame_latency{};
    std::string presentation_backend="aeris_d3d11_dcomp",fallback_reason;
    uint64_t backend_switches{},layered_submissions{},layered_buffer_creations{};
    bool software_device{};
    uint64_t readback_timeouts{};
    uint64_t present_busy{};
    double layered_readback_ms{},layered_update_ms{};
    int64_t frame_statistics_result{};
    uint64_t submitted_present_id{}, displayed_present_id{}, display_refresh_count{}, display_sync_refresh_count{},
        display_sync_qpc{};
    double compositor_refresh_ms{};
    uint64_t compositor_pending_frames{};
    unsigned game_pid{}, dpi{};
    std::string last_hide_reason,last_snapshot_state;
    double last_hidden_sample_age_ms{},last_hidden_camera_age_ms{};
    unsigned last_foreground_pid{};
    std::wstring adapter_description;
    unsigned vendor_id{},device_id{};
    int64_t last_device_error{};
    int target_x{}, target_y{}, overlay_x{}, overlay_y{};
    uintptr_t monitor{};
    uint64_t audit_process{}, audit_world{}, audit_camera{}, audit_frames{}, audit_overflow{};
    std::map<EntityId, SubmittedActorDiagnostics> submitted_actors;
};
class GpuOverlay
{
    struct Impl;
    std::unique_ptr<Impl> impl_;

  public:
    GpuOverlay();
    ~GpuOverlay();
    void present(RenderFrame, std::function<RenderFrame()> late = {},
                 std::function<std::optional<RenderFrame>(const RenderFrame &)> revise = {});
    void hide(const char* reason=nullptr);
    RendererDiagnostics diagnostics() const;
    std::vector<unsigned char> render_test(const RenderFrame &, int, int);
    bool frame_capacity_test(unsigned);
    bool moving_clear_test(unsigned);
    bool timeout_hides_test();
    bool device_recovery_test();
    bool frame_validation_test();
    bool late_reprojection_test();
    bool layered_fallback_test();
    bool compatibility_recovery_test();
};
Json presentation_diagnostic(const RendererDiagnostics &);
RenderFrame build_gpu_frame_header(const Snapshot &);
RenderFrame build_gpu_frame(const Snapshot &, const Config &);
RenderFrame build_gpu_frame(const Snapshot &, const Config &, const CameraSample &, const EspPoseHistory * = nullptr,
                            const EspDisplaySample * = nullptr);
} // namespace fpv
