#include "src/ui/widgets/CameraWidget.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

#include <utility>

CameraWidget::CameraWidget(Camera* cam, ResetCameraCallback callback)
    : Widget("Camera View", WidgetCategory::Scene, u8"\uf030"), camera(cam),
      resetCameraCallback(std::move(callback)) {}

void CameraWidget::render() {
	WindowGuard wg(displayTitle().c_str(), &open_);
	if (!wg.visible()) return;

	ImGui::DragFloat("Move Speed", &camera->speed, 0.1f, 0.0f, 512.0f);
	float angDeg = glm::degrees(camera->angularSpeedRad);
	if (ImGui::SliderFloat("Angular Speed (deg/s)", &angDeg, 1.0f, 360.0f)) {
		camera->angularSpeedRad = glm::radians(angDeg);
	}
	glm::vec3 pos = camera->getPosition();
	ImGui::Text("Position: %.2f, %.2f, %.2f", pos.x, pos.y, pos.z);
	glm::quat orient = camera->getOrientation();
	glm::vec3 euler = glm::degrees(glm::eulerAngles(orient));
	ImGui::Text("Euler (deg): X=%.1f Y=%.1f Z=%.1f", euler.x, euler.y, euler.z);
	if (ImGui::Button("Reset Camera") && resetCameraCallback) {
		resetCameraCallback();
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("Restore the camera pose the active scene was first framed with.");
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset Orientation")) {
		*camera = Camera(camera->getPosition(), camera->getOrientation());
	}
}
