/* Global THREE is supplied by the bundled renderer. Distances are metres. */
class Survey {
  constructor() {
    this.radius = 250;
    this.position = new THREE.Vector3(this.radius + 1.75, 0, 0);
    this.heading = new THREE.Vector3(0, 1, 0);
    this.ship = new THREE.Vector3(1, .031, 0).normalize().multiplyScalar(this.radius + 2.2);
    this.pitch = 0;
    this.jumpSpeed = 0;
    this.flying = false;
  }
  altitude() { return this.position.length() - this.radius; }
  board() {
    if (!this.flying && this.position.distanceTo(this.ship) < 8.5) {
      this.flying = true;
      this.position.copy(this.ship);
      this.jumpSpeed = 0;
    } else if (this.flying && this.altitude() < 2.55) {
      this.flying = false;
      this.position.addScaledVector(this.heading, 5.2).setLength(this.radius + 1.75);
    }
  }
  jump() {
    if (!this.flying && this.altitude() < 1.76) this.jumpSpeed = 4.5;
  }
  view() {
    const up = this.position.clone().normalize();
    return this.heading.clone().multiplyScalar(Math.cos(this.pitch)).addScaledVector(up, Math.sin(this.pitch)).normalize();
  }
  look(x,y) {
    this.heading.applyAxisAngle(this.position.clone().normalize(), -x * .002);
    this.pitch = THREE.MathUtils.clamp(this.pitch - y * .002, -1.48, 1.48);
  }
  step(dt,forward,side,lift,boost) {
    const up = this.position.clone().normalize();
    const right = this.heading.clone().cross(up).normalize();
    const motion = (this.flying ? this.view() : this.heading.clone()).multiplyScalar(forward).addScaledVector(right,side);
    if (this.flying) motion.addScaledVector(up,lift);
    motion.clampLength(0,1);
    const distance = dt*(this.flying ? (boost ? 240 : 42) : 5.6);
    const nextRadius = this.position.length() + motion.dot(up)*distance;
    this.position.addScaledVector(motion,distance).setLength(nextRadius);
    if (!this.flying) {
      this.jumpSpeed -= 9.8 * dt;
      this.position.addScaledVector(up,this.jumpSpeed * dt);
    }
    const floor = this.radius + (this.flying ? 2.2 : 1.75);
    if (this.position.length() <= floor) {
      this.position.setLength(floor);
      this.jumpSpeed = 0;
    }
    this.heading.projectOnPlane(this.position.clone().normalize()).normalize();
    if (this.flying) this.ship.copy(this.position);
  }
}
if (typeof module !== 'undefined') module.exports = Survey;
