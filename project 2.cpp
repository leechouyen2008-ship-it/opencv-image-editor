#include <opencv2/opencv.hpp>
#include <iostream>
#include <vector>
#include <string>
#include <ctime>

using namespace cv;
using namespace std;

// 攝影機與圖像
VideoCapture cap;
Mat originalImage, currentImage;

// UI 狀態控制
bool shotTaken = false;
bool editing = false;
bool loadButtonActive = true;

// 按鈕區域
Rect buttonArea;
int buttonRadius = 30;
Rect loadButtonArea;
Rect textButtonArea;

// 模式
int mode = 0; // 0: 無, 1: 亮度, 2: 對比, 3: 負片, 4: 二值化, 5: 漸層

// 濾鏡參數
int brightness = 100;
int contrast = 100;
int thresh = 127;

// 文字輸入
bool addingText = false;
string inputText;
Point textPosition;
int textAlignMode = 0; // 0: 左對齊, 1: 置中, 2: 右對齊
int maxCharsPerLine = 10;

// 文字結構
struct TextItem {
    string text;
    Point pos;
    int align;
    int maxLineChars;
};
vector<TextItem> texts;

// 直式滑桿
int sliderY = 150;
int sliderMin = 50, sliderMax = 300;

// 拖曳狀態
bool draggingText = false;
int draggedTextIndex = -1;
Point dragOffset;

// ----------- 功能區塊 ------------

// 保持比例縮放並置中，不變形
Mat resizeWithAspectRatio(const Mat& src, int targetWidth, int targetHeight) {
    float aspectSrc = src.cols / (float)src.rows;
    float aspectTarget = targetWidth / (float)targetHeight;

    Mat result(targetHeight, targetWidth, src.type(), Scalar::all(0));

    int newWidth, newHeight;
    if (aspectSrc > aspectTarget) {
        newWidth = targetWidth;
        newHeight = static_cast<int>(targetWidth / aspectSrc);
    }
    else {
        newHeight = targetHeight;
        newWidth = static_cast<int>(targetHeight * aspectSrc);
    }

    Mat resized;
    resize(src, resized, Size(newWidth, newHeight));

    int xOffset = (targetWidth - newWidth) / 2;
    int yOffset = (targetHeight - newHeight) / 2;

    resized.copyTo(result(Rect(xOffset, yOffset, newWidth, newHeight)));

    return result;
}

// 濾鏡與文字
void applyFilter() {
    if (originalImage.empty()) return;

    Mat temp = originalImage.clone();

    if (mode == 1) { // 亮度
        temp.convertTo(temp, -1, 1, brightness - 100);
    }
    else if (mode == 2) { // 對比
        temp.convertTo(temp, -1, contrast / 100.0, 0);
    }
    else if (mode == 3) { // 負片
        bitwise_not(temp, temp);
    }
    else if (mode == 4) { // 二值化
        Mat gray;
        cvtColor(temp, gray, COLOR_BGR2GRAY);
        threshold(gray, gray, thresh, 255, THRESH_BINARY);
        cvtColor(gray, temp, COLOR_GRAY2BGR);
    }
    else if (mode == 5) { // 漸層
        Mat gray;
        cvtColor(temp, gray, COLOR_BGR2GRAY);
        for (int y = 0; y < gray.rows; y++) {
            for (int x = 0; x < gray.cols; x++) {
                uchar value = gray.at<uchar>(y, x);
                if (value > thresh) {
                    temp.at<Vec3b>(y, x) = Vec3b(255 - y * 255 / gray.rows, y * 255 / gray.rows, 128);
                }
            }
        }
    }

    // 畫上所有文字
    for (const auto& t : texts) {
        string text = t.text;
        int chars = t.maxLineChars;
        int lineHeight = 30;
        int startY = t.pos.y;

        for (size_t i = 0; i < text.length(); i += chars) {
            string line = text.substr(i, chars);
            int baseline = 0;
            Size textSize = getTextSize(line, FONT_HERSHEY_SIMPLEX, 1.0, 2, &baseline);
            int x = t.pos.x;

            if (t.align == 1) x -= textSize.width / 2;
            else if (t.align == 2) x -= textSize.width;

            putText(temp, line, Point(x, startY), FONT_HERSHEY_SIMPLEX, 1.0, Scalar(255, 255, 255), 2);
            startY += lineHeight;
        }
    }

    temp.copyTo(currentImage);
}

// 對齊按鈕
void drawTextAlignmentButtons(Mat& img) {
    int baseY = 60;
    int w = 40, h = 30;

    for (int i = 0; i < 3; ++i) {
        Rect btn(10 + i * (w + 5), baseY, w, h);
        rectangle(img, btn, Scalar(100, 100, 100), FILLED);
        if (i == textAlignMode) rectangle(img, btn, Scalar(0, 255, 0), 2);
        string label = (i == 0 ? "L" : i == 1 ? "C" : "R");
        putText(img, label, Point(btn.x + 10, btn.y + 22), FONT_HERSHEY_SIMPLEX, 0.6, Scalar(255, 255, 255), 2);
    }
}

// 垂直滑桿
void drawVerticalSlider(Mat& img) {
    int sliderX = img.cols - 40;
    int sliderTop = sliderMin;
    int sliderBottom = sliderMax;

    line(img, Point(sliderX, sliderTop), Point(sliderX, sliderBottom), Scalar(200, 200, 200), 2);
    circle(img, Point(sliderX, sliderY), 10, Scalar(255, 0, 0), FILLED);

    string val = to_string(maxCharsPerLine);
    putText(img, val, Point(sliderX - 20, sliderTop - 10), FONT_HERSHEY_SIMPLEX, 0.6, Scalar(0, 0, 255), 2);
}

// 滑鼠事件
void onMouse(int event, int x, int y, int flags, void*) {
    Point pt(x, y);

    if (!editing) {
        if (event == EVENT_LBUTTONDOWN) {
            if (buttonArea.contains(pt)) shotTaken = true;
            else if (loadButtonActive && loadButtonArea.contains(pt)) {
                string path;
                cout << "請輸入圖片路徑：";
                cin >> path;
                Mat img = imread(path);
                if (!img.empty()) {
                    originalImage = resizeWithAspectRatio(img, 360, 640);
                    currentImage = originalImage.clone();
                    editing = true;
                    destroyWindow("Camera");
                    namedWindow("Image", WINDOW_AUTOSIZE);
                    setMouseCallback("Image", onMouse);
                    imshow("Image", currentImage);
                    cout << "已載入圖片，進入編輯模式！" << endl;
                }
                else cout << "載入失敗" << endl;
            }
        }
    }
    else {
        if (event == EVENT_LBUTTONDOWN) {
            // 點文字新增按鈕
            if (textButtonArea.contains(pt)) {
                addingText = true;
                textPosition = pt;
                inputText.clear();
                cout << "請輸入文字（Enter 結束）：" << endl;
                return;
            }

            // 對齊按鈕
            int baseY = 60, w = 40, h = 30;
            for (int i = 0; i < 3; ++i) {
                Rect btn(10 + i * (w + 5), baseY, w, h);
                if (btn.contains(pt)) {
                    textAlignMode = i;
                    applyFilter();
                    imshow("Image", currentImage);
                    return;
                }
            }

            // 滑桿
            int sliderX = currentImage.cols - 40;
            if (abs(x - sliderX) <= 15 && y >= sliderMin && y <= sliderMax) {
                sliderY = y;
                maxCharsPerLine = max(1, (sliderMax - sliderY) / 10);
                applyFilter();
                imshow("Image", currentImage);
                return;
            }

            // 拖曳文字
            for (int i = (int)texts.size() - 1; i >= 0; --i) {
                TextItem& t = texts[i];
                int lineHeight = 30;
                string line = t.text.substr(0, min(t.maxLineChars, (int)t.text.length()));
                Size textSize = getTextSize(line, FONT_HERSHEY_SIMPLEX, 1.0, 2, 0);
                Rect textRect(t.pos.x, t.pos.y - lineHeight, textSize.width, lineHeight * 2);
                if (textRect.contains(pt)) {
                    draggingText = true;
                    draggedTextIndex = i;
                    dragOffset = pt - t.pos;
                    return;
                }
            }
        }
        else if (event == EVENT_MOUSEMOVE && draggingText && (flags & EVENT_FLAG_LBUTTON)) {
            if (draggedTextIndex >= 0 && draggedTextIndex < (int)texts.size()) {
                texts[draggedTextIndex].pos = pt - dragOffset;
                applyFilter();
                imshow("Image", currentImage);
            }
        }
        else if (event == EVENT_LBUTTONUP && draggingText) {
            draggingText = false;
            draggedTextIndex = -1;
        }
    }
}

int main() {
    cap.open(0);
    if (!cap.isOpened()) { cerr << "無法開啟攝影機！" << endl; return -1; }
    cap.set(CAP_PROP_FRAME_WIDTH, 640);
    cap.set(CAP_PROP_FRAME_HEIGHT, 480);

    int targetWidth = 360, targetHeight = 640;

    namedWindow("Camera");
    setMouseCallback("Camera", onMouse);

    Mat frame;

    cout << "點右下圓圈拍照，左下方白框載入圖片" << endl;

    bool trackbarBrightnessCreated = false;
    bool trackbarContrastCreated = false;
    bool trackbarThreshCreated = false;

    while (true) {
        if (!editing && !shotTaken) {
            cap >> frame;
            if (frame.empty()) break;

            float aspectTarget = targetWidth / (float)targetHeight;
            float aspectInput = frame.cols / (float)frame.rows;

            Rect cropRegion;
            if (aspectInput > aspectTarget) {
                int newWidth = int(frame.rows * aspectTarget);
                int xOffset = (frame.cols - newWidth) / 2;
                cropRegion = Rect(xOffset, 0, newWidth, frame.rows);
            }
            else {
                int newHeight = int(frame.cols / aspectTarget);
                int yOffset = (frame.rows - newHeight) / 2;
                cropRegion = Rect(0, yOffset, frame.cols, newHeight);
            }

            Mat cropped = frame(cropRegion);
            resize(cropped, frame, Size(targetWidth, targetHeight));

            Mat frameForDisplay = frame.clone();
            int w = frame.cols, h = frame.rows;
            buttonArea = Rect(w / 2 - buttonRadius, h - 100, buttonRadius * 2, buttonRadius * 2);
            circle(frameForDisplay, Point(buttonArea.x + buttonRadius, buttonArea.y + buttonRadius), buttonRadius, Scalar(255, 255, 255), -1);

            loadButtonArea = Rect(10, h - 50, 40, 40);
            if (loadButtonActive) {
                rectangle(frameForDisplay, loadButtonArea, Scalar(255, 255, 255), FILLED);
                putText(frameForDisplay, "L", Point(loadButtonArea.x + 10, loadButtonArea.y + 30), FONT_HERSHEY_SIMPLEX, 0.8, Scalar(0, 0, 0), 2);
            }

            imshow("Camera", frameForDisplay);
        }

        if (shotTaken) {
            originalImage = frame.clone();
            currentImage = frame.clone();
            editing = true;
            shotTaken = false;
            draggingText = false;
            draggedTextIndex = -1;

            destroyWindow("Camera");
            namedWindow("Image", WINDOW_AUTOSIZE);
            setMouseCallback("Image", onMouse);
            imshow("Image", currentImage);

            cout << "已拍照，進入編輯模式！" << endl;
            cout << "按鍵操作：" << endl;
            cout << "1：亮度 2：對比 3：負片 4：二值化 5：漸層填色 r：重設 s：儲存 esc：離開" << endl;
        }

        if (editing) {
            if (addingText) {
                int key = waitKey(0);
                if (key == 13 || key == 10) {
                    if (!inputText.empty()) {
                        TextItem newText;
                        newText.text = inputText;
                        newText.pos = textPosition;
                        newText.align = textAlignMode;
                        newText.maxLineChars = maxCharsPerLine;
                        texts.push_back(newText);
                        applyFilter();
                    }
                    addingText = false;
                    inputText.clear();
                }
                else if (key == 8 || key == 127) {
                    if (!inputText.empty()) inputText.pop_back();
                }
                else if (key >= 32 && key < 127) inputText += (char)key;
                continue;
            }

            Mat temp = currentImage.clone();
            textButtonArea = Rect(10, 10, 60, 40);
            rectangle(temp, textButtonArea, Scalar(50, 50, 50), FILLED);
            putText(temp, "Aa", Point(textButtonArea.x + 10, textButtonArea.y + 30), FONT_HERSHEY_SIMPLEX, 1.0, Scalar(255, 255, 255), 2);

            drawTextAlignmentButtons(temp);
            drawVerticalSlider(temp);
            imshow("Image", temp);

            int key = waitKey(30);
            if (key == 27) break;

            if (key == '1') { mode = 1; if (!trackbarBrightnessCreated) { createTrackbar("亮度", "Image", &brightness, 200, [](int, void*) { if (mode == 1) applyFilter(); }); trackbarBrightnessCreated = true; } applyFilter(); }
            else if (key == '2') { mode = 2; if (!trackbarContrastCreated) { createTrackbar("對比", "Image", &contrast, 200, [](int, void*) { if (mode == 2) applyFilter(); }); trackbarContrastCreated = true; } applyFilter(); }
            else if (key == '3') { mode = 3; applyFilter(); }
            else if (key == '4') { mode = 4; if (!trackbarThreshCreated) { createTrackbar("門檻", "Image", &thresh, 255, [](int, void*) { if (mode == 4 || mode == 5) applyFilter(); }); trackbarThreshCreated = true; } applyFilter(); }
            else if (key == '5') { mode = 5; if (!trackbarThreshCreated) { createTrackbar("門檻", "Image", &thresh, 255, [](int, void*) { if (mode == 4 || mode == 5) applyFilter(); }); trackbarThreshCreated = true; } applyFilter(); }
            else if (key == 'r') { mode = 0; brightness = 100; contrast = 100; thresh = 127; texts.clear(); originalImage.copyTo(currentImage); applyFilter(); trackbarBrightnessCreated = trackbarContrastCreated = trackbarThreshCreated = false; }
            else if (key == 's') { string filename = "edited_" + to_string(time(NULL)) + ".png"; imwrite(filename, currentImage); cout << "已儲存為 " << filename << endl; }
        }

        if (!editing) { int key = waitKey(30); if (key == 27) break; }
    }

    cap.release();
    destroyAllWindows();
    return 0;
}
