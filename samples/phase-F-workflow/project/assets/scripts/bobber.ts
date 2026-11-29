// Bobs the entity up and down with a sine, from where it starts.
// SPEED and HEIGHT are module code, which a reload replaces, so a saved SPEED reaches a running game at once; phase
// and originY are the instance's own fields, which a reload keeps, so the motion carries on from where it is.
const SPEED = 2; // radians per second
const HEIGHT = 0.5;

export default class Bobber extends engine.Script {
    phase = 0; // radians
    originY = 0;

    onInit(): void {
        const transform = this.entity.get(engine.Transform);
        if (transform !== null) {
            this.originY = transform.position.y;
        }
    }

    onUpdate(dt: number): void {
        this.phase += dt * SPEED;
        const transform = this.entity.get(engine.Transform);
        if (transform !== null) {
            transform.position.y = this.originY + Math.sin(this.phase) * HEIGHT;
        }
    }
}
