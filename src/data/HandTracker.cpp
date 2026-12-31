#include "data/HandTracker.hpp"

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>

namespace airharp::data {

namespace {

struct PalmDet {
    cv::Rect2f bbox; // x, y, w, h in image pixels
    std::array<cv::Point2f, 7> landmarks;
    float score = 0.0f;
};

std::vector<cv::Point2f> buildPalmAnchors() {
    std::vector<cv::Point2f> anchors;
    anchors.reserve(2016);
    const std::pair<int, int> layers[2] = {{24, 2}, {12, 6}};
    for (auto [grid, reps] : layers) {
        for (int y = 0; y < grid; ++y) {
            for (int x = 0; x < grid; ++x) {
                float cx = (static_cast<float>(x) + 0.5f) / static_cast<float>(grid);
                float cy = (static_cast<float>(y) + 0.5f) / static_cast<float>(grid);
                for (int r = 0; r < reps; ++r) {
                    anchors.emplace_back(cx, cy);
                }
            }
        }
    }
    return anchors;
}

std::vector<PalmDet> detectPalms(cv::dnn::Net& palmNet,
                                 const cv::Mat& bgrFrame,
                                 const std::vector<cv::Point2f>& anchors,
                                 float scoreThresh = 0.42f,
                                 float nmsThresh = 0.55f) {
    constexpr int kInSize = 192;
    const int origW = bgrFrame.cols;
    const int origH = bgrFrame.rows;

    float ratio = std::min(static_cast<float>(kInSize) / origW,
                           static_cast<float>(kInSize) / origH);
    int newW = static_cast<int>(origW * ratio);
    int newH = static_cast<int>(origH * ratio);

    cv::Mat resized;
    cv::resize(bgrFrame, resized, cv::Size(newW, newH));

    int padW = kInSize - newW;
    int padH = kInSize - newH;
    int left = padW / 2;
    int top = padH / 2;
    int right = padW - left;
    int bottom = padH - top;

    cv::Mat padded;
    cv::copyMakeBorder(resized, padded, top, bottom, left, right, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));

    cv::Mat rgbFloat;
    cv::cvtColor(padded, rgbFloat, cv::COLOR_BGR2RGB);
    rgbFloat.convertTo(rgbFloat, CV_32FC3, 1.0 / 255.0);

    int dims[4] = {1, kInSize, kInSize, 3};
    cv::Mat inputBlob(4, dims, CV_32F, rgbFloat.data);

    palmNet.setInput(inputBlob);
    std::vector<cv::Mat> outs;
    palmNet.forward(outs, palmNet.getUnconnectedOutLayersNames());
    if (outs.size() < 2) return {};

    // Identify regressors (1, 2016, 18) and scores (1, 2016, 1)
    const cv::Mat* regMat = nullptr;
    const cv::Mat* scoreMat = nullptr;
    for (const auto& m : outs) {
        if (m.total() == 2016 * 18) regMat = &m;
        else if (m.total() == 2016) scoreMat = &m;
    }
    if (!regMat || !scoreMat) return {};

    const float* regPtr = regMat->ptr<float>();
    const float* scorePtr = scoreMat->ptr<float>();

    float scale = static_cast<float>(std::max(origW, origH));
    float padBiasX = static_cast<float>(left) / ratio;
    float padBiasY = static_cast<float>(top) / ratio;

    std::vector<cv::Rect2d> nmsBoxes;
    std::vector<float> nmsScores;
    std::vector<int> candidateIndices;

    for (int i = 0; i < 2016; ++i) {
        float logit = std::clamp(scorePtr[i], -30.0f, 30.0f);
        float prob = 1.0f / (1.0f + std::exp(-logit));
        if (prob < scoreThresh) continue;

        const float* r = regPtr + i * 18;
        float cx = (r[0] / kInSize + anchors[i].x) * scale - padBiasX;
        float cy = (r[1] / kInSize + anchors[i].y) * scale - padBiasY;
        float bw = (r[2] / kInSize) * scale;
        float bh = (r[3] / kInSize) * scale;

        nmsBoxes.emplace_back(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh);
        nmsScores.push_back(prob);
        candidateIndices.push_back(i);
    }

    std::vector<int> keep;
    cv::dnn::NMSBoxes(nmsBoxes, nmsScores, scoreThresh, nmsThresh, keep);

    std::vector<PalmDet> results;
    for (int k : keep) {
        int anchorIdx = candidateIndices[k];
        const float* r = regPtr + anchorIdx * 18;

        PalmDet det;
        det.bbox = cv::Rect2f(
            static_cast<float>(nmsBoxes[k].x),
            static_cast<float>(nmsBoxes[k].y),
            static_cast<float>(nmsBoxes[k].width),
            static_cast<float>(nmsBoxes[k].height)
        );
        det.score = nmsScores[k];

        for (int l = 0; l < 7; ++l) {
            float lx = (r[4 + l * 2] / kInSize + anchors[anchorIdx].x) * scale - padBiasX;
            float ly = (r[4 + l * 2 + 1] / kInSize + anchors[anchorIdx].y) * scale - padBiasY;
            det.landmarks[l] = cv::Point2f(lx, ly);
        }
        results.push_back(det);
        if (results.size() >= 2) break; // Max 2 hands
    }
    return results;
}

struct CropResult {
    cv::Mat image;
    cv::Point2f boxMin;
    cv::Point2f boxMax;
    cv::Point2f bias;
};

CropResult cropAndPadFromPalm(const cv::Mat& image,
                              cv::Point2f boxMin,
                              cv::Point2f boxMax,
                              bool forRotation) {
    cv::Point2f wh = boxMax - boxMin;
    cv::Point2f shift = forRotation ? cv::Point2f(0.0f, 0.0f) : cv::Point2f(0.0f, -0.4f * wh.y);
    boxMin += shift;
    boxMax += shift;

    cv::Point2f center = (boxMin + boxMax) * 0.5f;
    wh = boxMax - boxMin;
    float enlarge = forRotation ? 4.0f : 3.0f;
    cv::Point2f half = wh * (enlarge * 0.5f);

    int x1 = std::clamp(static_cast<int>(center.x - half.x), 0, image.cols);
    int y1 = std::clamp(static_cast<int>(center.y - half.y), 0, image.rows);
    int x2 = std::clamp(static_cast<int>(center.x + half.x), 0, image.cols);
    int y2 = std::clamp(static_cast<int>(center.y + half.y), 0, image.rows);

    CropResult res;
    if (x2 <= x1 + 2 || y2 <= y1 + 2) {
        return res;
    }

    cv::Mat cropped = image(cv::Rect(x1, y1, x2 - x1, y2 - y1));
    int sideLen = forRotation
        ? static_cast<int>(std::hypot(static_cast<float>(cropped.rows), static_cast<float>(cropped.cols)))
        : std::max(cropped.rows, cropped.cols);
    sideLen = std::max(sideLen, 4);

    int padH = std::max(0, sideLen - cropped.rows);
    int padW = std::max(0, sideLen - cropped.cols);
    int left = padW / 2;
    int top = padH / 2;
    int right = padW - left;
    int bottom = padH - top;

    cv::copyMakeBorder(cropped, res.image, top, bottom, left, right, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
    res.boxMin = cv::Point2f(static_cast<float>(x1), static_cast<float>(y1));
    res.boxMax = cv::Point2f(static_cast<float>(x2), static_cast<float>(y2));
    res.bias = cv::Point2f(static_cast<float>(x1 - left), static_cast<float>(y1 - top));
    return res;
}

cv::Mat makeRotationMatrix2D(cv::Point2f center, double angleDeg, double scale = 1.0) {
    double rad = angleDeg * (M_PI / 180.0);
    double alpha = scale * std::cos(rad);
    double beta = scale * std::sin(rad);
    cv::Mat M(2, 3, CV_64F);
    M.at<double>(0, 0) = alpha;
    M.at<double>(0, 1) = beta;
    M.at<double>(0, 2) = (1.0 - alpha) * center.x - beta * center.y;
    M.at<double>(1, 0) = -beta;
    M.at<double>(1, 1) = alpha;
    M.at<double>(1, 2) = beta * center.x + (1.0 - alpha) * center.y;
    return M;
}

bool estimateHandPose(cv::dnn::Net& handNet,
                      const cv::Mat& bgrFrame,
                      const PalmDet& palm,
                      core::HandData& outHand,
                      float confThresh = 0.50f) {
    constexpr int kInSize = 224;

    cv::Point2f pMin(palm.bbox.x, palm.bbox.y);
    cv::Point2f pMax(palm.bbox.x + palm.bbox.width, palm.bbox.y + palm.bbox.height);

    CropResult pre = cropAndPadFromPalm(bgrFrame, pMin, pMax, true);
    if (pre.image.empty()) return false;

    cv::Mat rgbImg;
    cv::cvtColor(pre.image, rgbImg, cv::COLOR_BGR2RGB);

    cv::Point2f localMin = pre.boxMin - pre.bias;
    cv::Point2f localMax = pre.boxMax - pre.bias;

    std::array<cv::Point2f, 7> localLm;
    for (int i = 0; i < 7; ++i) {
        localLm[i] = palm.landmarks[i] - pre.bias;
    }

    // Palm base (0) -> Middle finger base (2) defines vertical hand orientation
    cv::Point2f p1 = localLm[0];
    cv::Point2f p2 = localLm[2];
    double radians = (M_PI * 0.5) - std::atan2(-(p2.y - p1.y), (p2.x - p1.x));
    radians -= 2.0 * M_PI * std::floor((radians + M_PI) / (2.0 * M_PI));
    double angleDeg = radians * (180.0 / M_PI);

    cv::Point2f center = (localMin + localMax) * 0.5f;
    cv::Mat rotMat = makeRotationMatrix2D(center, angleDeg, 1.0);

    cv::Mat rotatedImg;
    cv::warpAffine(rgbImg, rotatedImg, rotMat, rgbImg.size());

    cv::Point2f rotMin(1e9f, 1e9f), rotMax(-1e9f, -1e9f);
    for (int i = 0; i < 7; ++i) {
        double rx = rotMat.at<double>(0, 0) * localLm[i].x + rotMat.at<double>(0, 1) * localLm[i].y + rotMat.at<double>(0, 2);
        double ry = rotMat.at<double>(1, 0) * localLm[i].x + rotMat.at<double>(1, 1) * localLm[i].y + rotMat.at<double>(1, 2);
        rotMin.x = std::min(rotMin.x, static_cast<float>(rx));
        rotMin.y = std::min(rotMin.y, static_cast<float>(ry));
        rotMax.x = std::max(rotMax.x, static_cast<float>(rx));
        rotMax.y = std::max(rotMax.y, static_cast<float>(ry));
    }

    CropResult crop = cropAndPadFromPalm(rotatedImg, rotMin, rotMax, false);
    if (crop.image.empty()) return false;

    cv::Mat resized;
    cv::resize(crop.image, resized, cv::Size(kInSize, kInSize), 0, 0, cv::INTER_AREA);
    cv::Mat floatCrop;
    resized.convertTo(floatCrop, CV_32FC3, 1.0 / 255.0);

    int dims[4] = {1, kInSize, kInSize, 3};
    cv::Mat inputBlob(4, dims, CV_32F, floatCrop.data);

    handNet.setInput(inputBlob);
    std::vector<cv::Mat> outs;
    handNet.forward(outs, handNet.getUnconnectedOutLayersNames());
    if (outs.size() < 3) return false;

    float conf = outs[1].ptr<float>()[0];
    if (conf < confThresh) return false;

    float handedness = outs[2].ptr<float>()[0];
    const float* lmPtr = outs[0].ptr<float>(); // 21 * 3

    cv::Point2f rotWh = crop.boxMax - crop.boxMin;
    float scaleFactor = std::max(rotWh.x / kInSize, rotWh.y / kInSize);

    // Coordinate rotation matrix (2x2)
    cv::Mat coordsRot = makeRotationMatrix2D(cv::Point2f(0.0f, 0.0f), angleDeg, 1.0);
    double c00 = coordsRot.at<double>(0, 0), c01 = coordsRot.at<double>(0, 1);
    double c10 = coordsRot.at<double>(1, 0), c11 = coordsRot.at<double>(1, 1);

    // Invert rotation matrix to map cropped center back to original image coords
    double r00 = rotMat.at<double>(0, 0), r01 = rotMat.at<double>(0, 1), tx = rotMat.at<double>(0, 2);
    double r10 = rotMat.at<double>(1, 0), r11 = rotMat.at<double>(1, 1), ty = rotMat.at<double>(1, 2);

    // Transpose of orthonormal 2x2 rotation
    double ir00 = r00, ir01 = r10;
    double ir10 = r01, ir11 = r11;
    double itx = -(ir00 * tx + ir01 * ty);
    double ity = -(ir10 * tx + ir11 * ty);

    cv::Point2f cropCenter = (crop.boxMin + crop.boxMax) * 0.5f;
    float origCenterX = static_cast<float>(ir00 * cropCenter.x + ir01 * cropCenter.y + itx);
    float origCenterY = static_cast<float>(ir10 * cropCenter.x + ir11 * cropCenter.y + ity);

    float invW = 1.0f / static_cast<float>(bgrFrame.cols);
    float invH = 1.0f / static_cast<float>(bgrFrame.rows);

    for (int i = 0; i < 21; ++i) {
        float lx = (lmPtr[i * 3 + 0] - kInSize * 0.5f) * scaleFactor;
        float ly = (lmPtr[i * 3 + 1] - kInSize * 0.5f) * scaleFactor;
        float lz = lmPtr[i * 3 + 2] * scaleFactor;

        // Matches np.dot(landmarks[:, :2], coords_rotation_matrix[:, :2])
        float rx = static_cast<float>(lx * c00 + ly * c10);
        float ry = static_cast<float>(lx * c01 + ly * c11);

        float finalX = rx + origCenterX + pre.bias.x;
        float finalY = ry + origCenterY + pre.bias.y;

        outHand.landmarks[i] = {std::clamp(finalX * invW, 0.0f, 1.0f),
                                std::clamp(finalY * invH, 0.0f, 1.0f)};
        outHand.depths[i] = lz;
    }

    outHand.confidence = conf;
    outHand.handedness = handedness;
    outHand.valid = true;
    return true;
}

bool openCamera(cv::VideoCapture& cap, const std::string& cameraSource) {
    if (!cameraSource.empty()) {
        // Numeric index?
        bool allDigits = std::all_of(cameraSource.begin(), cameraSource.end(), ::isdigit);
        if (allDigits) {
            int idx = std::stoi(cameraSource);
            if (cap.open(idx, cv::CAP_V4L2) || cap.open(idx)) return true;
        } else {
            if (cap.open(cameraSource, cv::CAP_V4L2) || cap.open(cameraSource)) return true;
        }
        return false;
    }

    // Auto-probe: prioritize /dev/video10 (Infinix scrcpy v4l2loopback sink), then 0..2
    if (cap.open("/dev/video10", cv::CAP_V4L2)) {
        std::cout << "[Vision] Opened Infinix virtual camera at /dev/video10\n";
        return true;
    }
    for (int idx : {0, 1, 2}) {
        if (cap.open(idx, cv::CAP_V4L2) || cap.open(idx)) {
            std::cout << "[Vision] Opened camera index " << idx << "\n";
            return true;
        }
    }
    return false;
}

} // namespace

struct HandTracker::Impl {};

HandTracker::HandTracker() : impl_(std::make_unique<Impl>()) {}

HandTracker::~HandTracker() {
    stop();
}

bool HandTracker::start(const std::string& palmModelPath,
                        const std::string& handModelPath,
                        const std::string& segModelPath,
                        const std::string& cameraSource) {
    stop();
    stopRequested_.store(false, std::memory_order_relaxed);
    worker_ = std::thread(&HandTracker::workerLoop, this, palmModelPath, handModelPath, segModelPath, cameraSource);
    return true;
}

void HandTracker::stop() {
    stopRequested_.store(true, std::memory_order_relaxed);
    if (worker_.joinable()) {
        worker_.join();
    }
}

void HandTracker::getSnapshot(TrackerSnapshot& outSnapshot, bool copyFrameIfNew, uint64_t lastSeq) {
    std::lock_guard<std::mutex> lock(mutex_);
    outSnapshot.hands = latest_.hands;
    outSnapshot.trackerFps = latest_.trackerFps;
    outSnapshot.cameraOnline = latest_.cameraOnline;
    outSnapshot.frameWidth = latest_.frameWidth;
    outSnapshot.frameHeight = latest_.frameHeight;
    outSnapshot.frameSeq = latest_.frameSeq;
    if (copyFrameIfNew && latest_.frameSeq != lastSeq && !latest_.rgbFrame.empty()) {
        outSnapshot.rgbFrame = latest_.rgbFrame;
    }
}

void HandTracker::workerLoop(std::string palmModelPath, std::string handModelPath, std::string segModelPath, std::string cameraSource) {
    cv::dnn::Net palmNet;
    cv::dnn::Net handNet;
    cv::dnn::Net segNet;
    bool modelsLoaded = false;
    bool segLoaded = false;

    try {
        palmNet = cv::dnn::readNet(palmModelPath);
        handNet = cv::dnn::readNet(handModelPath);
        palmNet.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        palmNet.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        handNet.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        handNet.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        modelsLoaded = true;
        std::cout << "[Vision] Loaded MediaPipe Hands ONNX models successfully.\n";
    } catch (const cv::Exception& e) {
        std::cerr << "[Vision] Failed to load ONNX models: " << e.what() << "\n";
    }

    if (!segModelPath.empty()) {
        try {
            segNet = cv::dnn::readNet(segModelPath);
            segNet.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
            segNet.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
            segLoaded = true;
            std::cout << "[Vision] Loaded PP-HumanSeg ONNX model for virtual background.\n";
        } catch (const cv::Exception& e) {
            std::cerr << "[Vision] Background segmentation disabled: " << e.what() << "\n";
        }
    }

    cv::VideoCapture cap;
    if (!openCamera(cap, cameraSource)) {
        std::cout << "[Vision] No webcam found. Running in Mouse Simulation Mode (press M to toggle).\n";
        cameraOnline_.store(false, std::memory_order_relaxed);
        return;
    }

    cap.set(cv::CAP_PROP_FRAME_WIDTH, 1920);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT, 1080);
    cap.set(cv::CAP_PROP_FPS, 60);
    cap.set(cv::CAP_PROP_BUFFERSIZE, 1);

    cameraOnline_.store(true, std::memory_order_relaxed);
    const auto anchors = buildPalmAnchors();

    // MediaPipe-style temporal tracking: derive next-frame palm ROI from previous 21 landmarks
    // so back-of-hand, side angles, and occluded fingers stay locked without needing palm_det!
    constexpr int kPalmLmIds[7] = {0, 5, 9, 13, 17, 1, 2};
    std::array<core::HandData, 2> prevTrackedHands{};
    int framesSincePalmScan = 0;

    cv::Mat frame, mirrored, rgb;
    cv::Mat prevMask192;
    cv::Mat cachedCyberBg, cachedStudioBg;
    int cachedBgW = 0, cachedBgH = 0;

    auto ensureVirtualBgs = [&](int w, int h) {
        if (cachedBgW == w && cachedBgH == h) return;
        cachedBgW = w;
        cachedBgH = h;

        // 1. Cyber Synthwave Grid background (RGB)
        cachedCyberBg.create(h, w, CV_8UC3);
        for (int y = 0; y < h; ++y) {
            float t = static_cast<float>(y) / static_cast<float>(std::max(1, h - 1));
            uint8_t r = static_cast<uint8_t>(8 + 26 * t * t);
            uint8_t g = static_cast<uint8_t>(10 + 14 * (1.0f - std::fabs(t - 0.55f) * 1.8f));
            uint8_t b = static_cast<uint8_t>(22 + 48 * std::sin(t * 3.14159f));
            cv::Vec3b* row = cachedCyberBg.ptr<cv::Vec3b>(y);
            for (int x = 0; x < w; ++x) row[x] = cv::Vec3b(r, g, b);
        }
        // Subtle neon grid lines
        int step = std::max(48, w / 16);
        for (int x = 0; x < w; x += step) {
            cv::line(cachedCyberBg, cv::Point(x, 0), cv::Point(x, h), cv::Scalar(22, 58, 95), 1, cv::LINE_AA);
        }
        for (int y = 0; y < h; y += step) {
            cv::line(cachedCyberBg, cv::Point(0, y), cv::Point(w, y), cv::Scalar(28, 48, 88), 1, cv::LINE_AA);
        }
        // Horizon glow line
        int hy = static_cast<int>(h * 0.62f);
        cv::line(cachedCyberBg, cv::Point(0, hy), cv::Point(w, hy), cv::Scalar(95, 50, 145), 2, cv::LINE_AA);
        // Scattered subtle stars
        uint32_t sRng = 0x98765432u;
        for (int i = 0; i < 90; ++i) {
            sRng ^= sRng << 13; sRng ^= sRng >> 17; sRng ^= sRng << 5;
            int sx = static_cast<int>(sRng % static_cast<uint32_t>(w));
            sRng ^= sRng << 13; sRng ^= sRng >> 17; sRng ^= sRng << 5;
            int sy = static_cast<int>(sRng % static_cast<uint32_t>(hy));
            int br = 120 + static_cast<int>(sRng % 120u);
            cv::circle(cachedCyberBg, cv::Point(sx, sy), (i % 5 == 0) ? 2 : 1, cv::Scalar(br, br, 255), -1, cv::LINE_AA);
        }

        // 2. Clean Dark Studio gradient background (RGB)
        cachedStudioBg.create(h, w, CV_8UC3);
        float cx = w * 0.5f, cy = h * 0.45f;
        float maxR = std::hypot(cx, cy);
        for (int y = 0; y < h; ++y) {
            cv::Vec3b* row = cachedStudioBg.ptr<cv::Vec3b>(y);
            for (int x = 0; x < w; ++x) {
                float d = std::min(1.0f, std::hypot(x - cx, y - cy) / maxR);
                float v = 1.0f - d * d;
                row[x] = cv::Vec3b(
                    static_cast<uint8_t>(10 + 22 * v),
                    static_cast<uint8_t>(13 + 26 * v),
                    static_cast<uint8_t>(20 + 36 * v)
                );
            }
        }
    };

    auto fpsTimer = std::chrono::steady_clock::now();
    int framesThisSec = 0;
    float measuredFps = 0.0f;

    while (!stopRequested_.load(std::memory_order_relaxed)) {
        if (!cap.read(frame) || frame.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        // Apply live rotation (press [R] to cycle 0/90/180/270)
        int rot = rotationSteps_.load(std::memory_order_relaxed);
        cv::Mat oriented;
        if (rot == 1) {
            cv::rotate(frame, oriented, cv::ROTATE_90_CLOCKWISE);
        } else if (rot == 2) {
            cv::rotate(frame, oriented, cv::ROTATE_180);
        } else if (rot == 3) {
            cv::rotate(frame, oriented, cv::ROTATE_90_COUNTERCLOCKWISE);
        } else {
            oriented = frame;
        }

        // Mirror horizontally for natural instrument play
        cv::flip(oriented, mirrored, 1);

        // Mild brightness/contrast polish (torch handles main lighting)
        cv::convertScaleAbs(mirrored, mirrored, 1.08, 6.0);

        std::array<core::HandData, 2> detectedHands{};
        if (modelsLoaded) {
            int slot = 0;
            const float fw = static_cast<float>(mirrored.cols);
            const float fh = static_cast<float>(mirrored.rows);

            // 1. Track previously locked hands directly from their 21 landmarks (tracks back-of-hand & curled fingers!)
            for (int i = 0; i < 2; ++i) {
                if (!prevTrackedHands[i].valid) continue;
                PalmDet trackedPalm;
                float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
                for (int k = 0; k < 7; ++k) {
                    int lmIdx = kPalmLmIds[k];
                    float lx = prevTrackedHands[i].landmarks[lmIdx].x * fw;
                    float ly = prevTrackedHands[i].landmarks[lmIdx].y * fh;
                    trackedPalm.landmarks[k] = cv::Point2f(lx, ly);
                    minX = std::min(minX, lx);
                    minY = std::min(minY, ly);
                    maxX = std::max(maxX, lx);
                    maxY = std::max(maxY, ly);
                }
                trackedPalm.bbox = cv::Rect2f(minX, minY, std::max(20.0f, maxX - minX), std::max(20.0f, maxY - minY));
                trackedPalm.score = prevTrackedHands[i].confidence;

                if (estimateHandPose(handNet, mirrored, trackedPalm, detectedHands[slot], 0.52f)) {
                    ++slot;
                }
            }

            // 2. Run palm detector only when we have < 2 hands (or periodically to pick up a new hand)
            ++framesSincePalmScan;
            if (slot == 0 || (slot < 2 && framesSincePalmScan >= 6)) {
                framesSincePalmScan = 0;
                auto palms = detectPalms(palmNet, mirrored, anchors, 0.36f, 0.55f);
                for (const auto& palm : palms) {
                    if (slot >= 2) break;
                    // Skip if this palm overlaps an already tracked hand
                    cv::Point2f pCenter(palm.bbox.x + palm.bbox.width * 0.5f, palm.bbox.y + palm.bbox.height * 0.5f);
                    bool duplicate = false;
                    for (int s = 0; s < slot; ++s) {
                        float hx = detectedHands[s].landmarks[9].x * fw;
                        float hy = detectedHands[s].landmarks[9].y * fh;
                        if (std::hypot(pCenter.x - hx, pCenter.y - hy) < std::max(palm.bbox.width, palm.bbox.height) * 0.8f) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (duplicate) continue;

                    if (estimateHandPose(handNet, mirrored, palm, detectedHands[slot], 0.42f)) {
                        ++slot;
                    }
                }
            }

            // Final deduplication: never allow two skeletons on top of the same physical hand!
            if (detectedHands[0].valid && detectedHands[1].valid) {
                auto palmSz = [&](const core::HandData& hd) {
                    return std::hypot((hd.landmarks[9].x - hd.landmarks[0].x) * fw,
                                      (hd.landmarks[9].y - hd.landmarks[0].y) * fh);
                };
                float d01 = std::hypot((detectedHands[0].landmarks[9].x - detectedHands[1].landmarks[9].x) * fw,
                                       (detectedHands[0].landmarks[9].y - detectedHands[1].landmarks[9].y) * fh);
                float minSep = std::max(palmSz(detectedHands[0]), palmSz(detectedHands[1])) * 0.90f;
                if (d01 < minSep) {
                    if (detectedHands[0].confidence >= detectedHands[1].confidence) {
                        detectedHands[1].valid = false;
                    } else {
                        detectedHands[0] = detectedHands[1];
                        detectedHands[1].valid = false;
                    }
                }
            }

            if (detectedHands[0].valid && detectedHands[1].valid &&
                detectedHands[0].landmarks[0].x > detectedHands[1].landmarks[0].x) {
                std::swap(detectedHands[0], detectedHands[1]);
            }
            prevTrackedHands = detectedHands;
        }

        cv::cvtColor(mirrored, rgb, cv::COLOR_BGR2RGB);

        // Apply real-time AI background replacement (PP-HumanSeg) if enabled!
        BgMode mode = static_cast<BgMode>(bgMode_.load(std::memory_order_relaxed));
        if (segLoaded && mode != BgMode::Original) {
            cv::Mat segIn;
            cv::resize(rgb, segIn, cv::Size(192, 192), 0, 0, cv::INTER_LINEAR);
            cv::Mat blob = cv::dnn::blobFromImage(segIn, 1.0 / 127.5, cv::Size(192, 192),
                                                  cv::Scalar(127.5, 127.5, 127.5), false, false, CV_32F);
            segNet.setInput(blob);
            cv::Mat out = segNet.forward(); // (1, 2, 192, 192)

            if (out.dims == 4 && out.size[1] >= 2) {
                int mh = out.size[2];
                int mw = out.size[3];
                const float* bgPtr = out.ptr<float>(0, 0);
                const float* fgPtr = out.ptr<float>(0, 1);

                cv::Mat mask192(mh, mw, CV_32F);
                float* mPtr = mask192.ptr<float>();
                for (int i = 0; i < mh * mw; ++i) {
                    // PP-HumanSeg outputs softmax probabilities directly in [0, 1] (bg + fg == 1)
                    float prob = fgPtr[i];
                    float alpha = std::clamp((prob - 0.42f) / 0.22f, 0.0f, 1.0f);
                    mPtr[i] = alpha;
                }

                // Temporal smoothing to kill edge flicker
                if (prevMask192.size() == mask192.size()) {
                    cv::addWeighted(mask192, 0.72, prevMask192, 0.28, 0.0, mask192);
                }
                mask192.copyTo(prevMask192);
                cv::GaussianBlur(mask192, mask192, cv::Size(5, 5), 0);

                // Downscale display composite slightly if huge 1080p for blazing speed (keeps sharp look!)
                cv::Mat maskFull;
                cv::resize(mask192, maskFull, rgb.size(), 0, 0, cv::INTER_LINEAR);

                cv::Mat bgImg;
                if (mode == BgMode::CyberGrid) {
                    ensureVirtualBgs(rgb.cols, rgb.rows);
                    bgImg = cachedCyberBg;
                } else if (mode == BgMode::DarkStudio) {
                    ensureVirtualBgs(rgb.cols, rgb.rows);
                    bgImg = cachedStudioBg;
                } else {
                    // Bokeh Studio Blur
                    cv::Mat small;
                    cv::resize(rgb, small, cv::Size(rgb.cols / 4, rgb.rows / 4));
                    cv::GaussianBlur(small, small, cv::Size(15, 15), 0);
                    cv::resize(small, bgImg, rgb.size(), 0, 0, cv::INTER_LINEAR);
                    bgImg *= 0.45;
                }

                // Fast alpha blend: out = fg * alpha + bg * (1 - alpha)
                for (int y = 0; y < rgb.rows; ++y) {
                    cv::Vec3b* fgRow = rgb.ptr<cv::Vec3b>(y);
                    const cv::Vec3b* bgRow = bgImg.ptr<cv::Vec3b>(y);
                    const float* aRow = maskFull.ptr<float>(y);
                    for (int x = 0; x < rgb.cols; ++x) {
                        float a = aRow[x];
                        if (a < 0.01f) {
                            fgRow[x] = bgRow[x];
                        } else if (a < 0.99f) {
                            float inv = 1.0f - a;
                            fgRow[x][0] = static_cast<uint8_t>(fgRow[x][0] * a + bgRow[x][0] * inv);
                            fgRow[x][1] = static_cast<uint8_t>(fgRow[x][1] * a + bgRow[x][1] * inv);
                            fgRow[x][2] = static_cast<uint8_t>(fgRow[x][2] * a + bgRow[x][2] * inv);
                        }
                    }
                }
            }
        }

        ++framesThisSec;
        auto now = std::chrono::steady_clock::now();
        float elapsed = std::chrono::duration<float>(now - fpsTimer).count();
        if (elapsed >= 0.5f) {
            measuredFps = static_cast<float>(framesThisSec) / elapsed;
            framesThisSec = 0;
            fpsTimer = now;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            latest_.hands = detectedHands;
            latest_.frameWidth = rgb.cols;
            latest_.frameHeight = rgb.rows;
            latest_.trackerFps = measuredFps;
            latest_.cameraOnline = true;
            latest_.frameSeq++;
            size_t bytes = static_cast<size_t>(rgb.cols) * static_cast<size_t>(rgb.rows) * 3;
            latest_.rgbFrame.resize(bytes);
            if (rgb.isContinuous()) {
                std::memcpy(latest_.rgbFrame.data(), rgb.data, bytes);
            } else {
                for (int r = 0; r < rgb.rows; ++r) {
                    std::memcpy(latest_.rgbFrame.data() + static_cast<size_t>(r) * rgb.cols * 3,
                                rgb.ptr(r), static_cast<size_t>(rgb.cols) * 3);
                }
            }
        }
    }

    cap.release();
    cameraOnline_.store(false, std::memory_order_relaxed);
}

} // namespace airharp::data
