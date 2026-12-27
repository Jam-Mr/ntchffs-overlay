#ifdef _WIN32
#include "overlay-export-queue.h"
#include "overlay-trimmer.h"
#include "overlay-string-utils.h"
#include <obs-module.h>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

extern "C" {
#include <libavformat/avformat.h>
obs_module_t *obs_current_module(void) { return nullptr; }
const char *obs_module_text(const char *key) { return key; }
}

static void Check(bool ok, const char *description)
{
	if (!ok)
		throw std::runtime_error(description);
	std::cout << "PASS: " << description << std::endl;
}

static std::pair<int, int> Tracks(const std::wstring &path)
{
	AVFormatContext *ctx = nullptr;
	const auto utf8 = overlay::util::WideToUtf8(path);
	if (avformat_open_input(&ctx, utf8.c_str(), nullptr, nullptr) < 0)
		throw std::runtime_error("Cannot open exported media");
	if (avformat_find_stream_info(ctx, nullptr) < 0) {
		avformat_close_input(&ctx);
		throw std::runtime_error("Cannot inspect exported media");
	}
	int v = 0, a = 0;
	for (unsigned i = 0; i < ctx->nb_streams; ++i) {
		v += ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO;
		a += ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO;
	}
	avformat_close_input(&ctx);
	return {v, a};
}

int wmain(int argc, wchar_t **argv)
{
	if (argc != 3) {
		std::cerr << "Usage: overlay-export-regression <generated two-audio-track MP4> <new empty output directory>\n";
		return 2;
	}
	try {
		const std::wstring input = argv[1];
		const std::filesystem::path dir(argv[2]);
		Check(std::filesystem::is_directory(dir) && std::filesystem::is_empty(dir), "isolated empty QA output directory");
		const auto path = [&](const wchar_t *name) { return (dir / name).wstring(); };
		Check(Tracks(input) == std::pair<int, int>{1, 2}, "fixture includes picture and two audio tracks");

		for (auto seed : RebuildPresetStore::DefaultSeedPresets()) {
			auto *data = RebuildPresetToObsData(seed);
			auto restored = RebuildPresetFromObsData(data);
			obs_data_release(data);
			Check(!restored.tracksConfigured && restored.keepAudio && restored.ShouldKeepAudioOrdinal(1),
			      "default preset roundtrip keeps audio");
		}
		auto configured = RebuildPresetStore::MakeSeedCopy();
		configured.tracksConfigured = true;
		configured.keepAudio = false;
		auto *data = RebuildPresetToObsData(configured);
		auto restored = RebuildPresetFromObsData(data);
		obs_data_release(data);
		Check(restored.tracksConfigured && !restored.ShouldKeepAudioOrdinal(0), "explicit video-only remains video-only");
		auto *legacy = obs_data_create_from_json("{\"keep_video\":true,\"keep_audio_ordinals\":[{\"i\":1}]}");
		auto migrated = RebuildPresetFromObsData(legacy);
		obs_data_release(legacy);
		Check(migrated.tracksConfigured && migrated.ShouldKeepAudioOrdinal(1) && !migrated.ShouldKeepAudioOrdinal(0), "legacy explicit audio ordinal restored");

		std::atomic<bool> cancel{false};
		std::atomic<double> progress{0.0};
		std::wstring error;
		auto copy = OverlayExportOptions::FromPreset(RebuildPresetStore::MakeSeedCopy());
		auto run = [&](const wchar_t *name, const OverlayExportOptions &opts, double start, double end) {
			const bool ok = overlay_export_run(input, path(name), start, end, opts, cancel, progress, error);
			if (!ok)
				std::wcerr << L"Export error: " << error << std::endl;
			return ok;
		};
		Check(run(L"trim.mp4", copy, 0.25, 3.0), "copy trim succeeds");
		Check(Tracks(path(L"trim.mp4")) == std::pair<int, int>{1, 2}, "copy trim retains both audio streams");
		auto one = copy;
		one.tracksConfigured = true;
		one.keepAudioOrdinals = {1};
		Check(run(L"one.mp4", one, 0.0, 3.0), "selected audio export succeeds");
		Check(Tracks(path(L"one.mp4")) == std::pair<int, int>{1, 1}, "only selected audio stream exported");

		auto none = copy;
		none.tracksConfigured = true;
		none.keepVideoTrack = false;
		none.keepAudioOrdinals = {99};
		Check(!overlay_export_run(input, path(L"missing.mp4"), 0, 2, none, cancel, progress, error) &&
			      !std::filesystem::exists(path(L"missing.mp4")), "missing selection fails without output");
		none.keepAudioOrdinals.clear();
		Check(!overlay_export_run(input, path(L"empty.mp4"), 0, 2, none, cancel, progress, error) &&
			      !std::filesystem::exists(path(L"empty.mp4")), "empty selection fails without output");
		none.streamIndicesToKeep = {99};
		Check(!overlay_export_run(input, path(L"invalid.mp4"), 0, 2, none, cancel, progress, error) &&
			      !std::filesystem::exists(path(L"invalid.mp4")), "invalid explicit index fails without output");

		auto reencode = OverlayExportOptions::FromPreset(RebuildPresetStore::MakeSeedBalanced());
		reencode.width = 320;
		reencode.height = 180;
		Check(run(L"encoded.mp4", reencode, 0.0, 2.0), "reencode succeeds");
		Check(Tracks(path(L"encoded.mp4")) == std::pair<int, int>{1, 2}, "reencode retains both audio streams");

		std::vector<OverlayExportSegment> segments{{input, 0.0, 2.0}, {input, 2.0, 4.0}};
		Check(overlay_export_merge_run(segments, path(L"merge.mp4"), copy, cancel, progress, error), "merge export succeeds");
		Check(Tracks(path(L"merge.mp4")) == std::pair<int, int>{1, 2}, "merge retains both audio streams");
		Check(!overlay_export_merge_run(segments, path(L"merge-invalid.mp4"), none, cancel, progress, error) &&
			      !std::filesystem::exists(path(L"merge-invalid.mp4")), "merge rejects invalid selection");

		const auto previousSize = std::filesystem::file_size(path(L"trim.mp4"));
		Check(!overlay_export_run(input, path(L"trim.mp4"), 0, 2, copy, cancel, progress, error) &&
			      std::filesystem::file_size(path(L"trim.mp4")) == previousSize, "existing export is not overwritten");
		OverlayTrimmer worker;
		Check(worker.StartRebuildExport(input, path(L"cancelled.mp4"), 0, 0, reencode), "worker starts");
		worker.RequestCancel();
		for (int i = 0; i < 1000 && worker.GetStatus() == OverlayTrimmer::Status::Trimming; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		Check(worker.GetStatus() == OverlayTrimmer::Status::Error &&
			      worker.GetLastError() == L"Cancelled" &&
			      !std::filesystem::exists(path(L"cancelled.mp4")), "immediate cancellation is honored");
		worker.Reset();

		// Wait for the worker to create a staged media file, then cancel.
		auto slower = reencode;
		slower.width = 1280;
		slower.height = 720;
		Check(worker.StartRebuildExport(input, path(L"cancel-mid.mp4"), 0, 0, slower), "mid-export worker starts");
		bool staged = false;
		for (int i = 0; i < 1000 && worker.GetStatus() == OverlayTrimmer::Status::Trimming; ++i) {
			for (const auto &entry : std::filesystem::directory_iterator(dir)) {
				if (entry.is_directory() && std::filesystem::exists(entry.path() / L"cancel-mid.mp4")) {
					staged = true;
					break;
				}
			}
			if (staged)
				break;
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		Check(staged, "worker creates staged file before cancellation");
		worker.RequestCancel();
		for (int i = 0; i < 1000 && worker.GetStatus() == OverlayTrimmer::Status::Trimming; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		Check(worker.GetStatus() == OverlayTrimmer::Status::Error &&
			      !std::filesystem::exists(path(L"cancel-mid.mp4")), "mid-export cancellation publishes no partial file");
		worker.Reset();

		// Persist, reload and clear the exact same production JSON format, in a QA-only path.
		const auto configPath = dir.parent_path() / L"queue-regression.json";
		const auto configUtf8 = overlay::util::WideToUtf8(configPath.wstring());
		{
			OverlayExportQueue saved(configUtf8);
			ExportQueueJob stored;
			stored.inputPath = input;
			stored.preset = RebuildPresetStore::MakeSeedBalanced();
			saved.Enqueue(stored);
			saved.SetBatchPreset(RebuildPresetStore::MakeSeedCopy());
			OverlayExportQueue reopened(configUtf8);
			reopened.Load();
			const auto loaded = reopened.GetJobs();
			Check(loaded.size() == 1 && loaded[0].preset.mode == RebuildMode::Copy &&
				      !loaded[0].preset.tracksConfigured && loaded[0].preset.keepAudio,
			      "saved queue and default audio selection survive reload");
			reopened.ClearAll();
			saved.ClearAll();
			OverlayExportQueue cleared(configUtf8);
			cleared.Load();
			Check(cleared.IsEmpty(), "cleared queue cannot be resurrected from backup");
		}

		OverlayExportQueue queue;
		queue.SetDefaultExportFolder(dir.wstring());
		queue.SetMaxParallel(2);
		ExportQueueJob job;
		job.inputPath = input;
		job.displayName = L"parallel";
		job.preset = RebuildPresetStore::MakeSeedBalanced();
		queue.Enqueue(job);
		queue.Enqueue(job);
		queue.SetBatchPreset(RebuildPresetStore::MakeSeedCopy());
		Check(queue.GetJobs()[0].preset.mode == RebuildMode::Copy, "batch preset updates queued metadata");
		Check(queue.Start(), "parallel queue starts");
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
		Check(queue.IsBusy(), "queue remains busy until completed workers are harvested");
		bool completion = false;
		for (int i = 0; i < 1000 && queue.IsBusy(); ++i) {
			completion = queue.Tick() || completion;
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		auto jobs = queue.GetJobs();
		Check(completion && !queue.IsBusy() && jobs.size() == 2 &&
			      jobs[0].status == ExportJobStatus::Success && jobs[1].status == ExportJobStatus::Success,
		      "parallel queue completes and reports successful harvest");
		Check(jobs[0].outputPath != jobs[1].outputPath &&
			      Tracks(jobs[0].outputPath) == std::pair<int, int>{1, 2} &&
			      Tracks(jobs[1].outputPath) == std::pair<int, int>{1, 2},
		      "parallel exports use unique names and preserve audio");
		for (const auto &entry : std::filesystem::directory_iterator(dir))
			Check(!entry.is_directory(), "no abandoned output staging directory");
		std::cout << "All export regression checks passed." << std::endl;
		return 0;
	} catch (const std::exception &e) {
		std::cerr << "FAIL: " << e.what() << std::endl;
		return 1;
	}
}
#endif
