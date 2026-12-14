import math


def generate_motor_boat():
    vertices = []
    faces = []

    def add_vertex(x, y, z):
        vertices.append((float(x), float(y), float(z)))
        return len(vertices)

    def add_tri(v1, v2, v3):
        faces.append((v1, v2, v3))

    def add_quad(v1, v2, v3, v4):
        add_tri(v1, v2, v3)
        add_tri(v1, v3, v4)

    def add_extruded_quad(v1, v2, v3, v4, dx, dy, dz):
        """Extrude a quad by (dx, dy, dz) into a closed 3D prism."""
        p = [vertices[idx - 1] for idx in (v1, v2, v3, v4)]
        b1 = add_vertex(p[0][0] + dx, p[0][1] + dy, p[0][2] + dz)
        b2 = add_vertex(p[1][0] + dx, p[1][1] + dy, p[1][2] + dz)
        b3 = add_vertex(p[2][0] + dx, p[2][1] + dy, p[2][2] + dz)
        b4 = add_vertex(p[3][0] + dx, p[3][1] + dy, p[3][2] + dz)
        add_quad(v1, v2, v3, v4)  # Front
        add_quad(b4, b3, b2, b1)  # Back
        add_quad(v1, b1, b2, v2)  # Side 1
        add_quad(v2, b2, b3, v3)  # Side 2
        add_quad(v3, b3, b4, v4)  # Side 3
        add_quad(v4, b4, b1, v1)  # Side 4

    # Cross-section stations along Z (bow at +5.0, transom at -4.5)
    z_starts = [5.0, 4.0, 2.0, 0.0, -2.0, -4.0, -4.5]

    # Each profile: [bottom_y, deck_y, bottom_width, deck_width]
    profiles = [
        [1.0,  1.5, 0.0, 0.0],   # Bow tip
        [0.2,  1.4, 0.5, 1.5],   # Bow curve
        [-0.3, 1.2, 1.5, 2.6],   # Mid bow
        [-0.4, 1.1, 1.8, 3.0],   # Mid boat
        [-0.4, 1.1, 1.8, 3.0],   # Aft
        [-0.3, 1.1, 1.7, 2.8],   # Stern
        [-0.3, 1.1, 1.7, 2.8],   # Transom (back flat)
    ]

    section_verts = []
    for z, (by, dy, bw, dw) in zip(z_starts, profiles):
        # 5 points per section:
        # 0: center bottom (keel)
        # 1: right chine (bottom edge)
        # 2: right gunwale (deck edge)
        # 3: left gunwale (deck edge)
        # 4: left chine (bottom edge)
        v0 = add_vertex(0.0, by, z)
        v1 = add_vertex(bw / 2.0, by + 0.1, z)
        v2 = add_vertex(dw / 2.0, dy, z)
        v3 = add_vertex(-dw / 2.0, dy, z)
        v4 = add_vertex(-bw / 2.0, by + 0.1, z)
        section_verts.append([v0, v1, v2, v3, v4])

    # Connect hull sections
    for i in range(len(section_verts) - 1):
        curr = section_verts[i]
        nxt = section_verts[i + 1]

        # Keel to right chine
        add_quad(curr[0], curr[1], nxt[1], nxt[0])
        # Right chine to right gunwale
        add_quad(curr[1], curr[2], nxt[2], nxt[1])
        # Keel to left chine
        add_quad(curr[4], curr[0], nxt[0], nxt[4])
        # Left chine to left gunwale
        add_quad(curr[3], curr[4], nxt[4], nxt[3])

    # Close the transom (back)
    back = section_verts[-1]
    add_tri(back[0], back[1], back[2])
    add_tri(back[0], back[2], back[3])
    add_tri(back[0], back[3], back[4])

    # Close the deck, leaving a cockpit between z = 2.0 and z = -2.0
    for i in range(len(section_verts) - 1):
        curr = section_verts[i]
        nxt = section_verts[i + 1]
        z_curr = z_starts[i]
        z_next = z_starts[i + 1]

        if z_curr > 2.0 or z_curr <= -2.0:
            # Solid foredeck and aft deck
            add_quad(curr[3], curr[2], nxt[2], nxt[3])
        else:
            # Cockpit area: build side decks, walls, and floor
            c_width = 1.8
            v_cr = add_vertex(c_width / 2.0, profiles[i][1], z_curr)
            v_cl = add_vertex(-c_width / 2.0, profiles[i][1], z_curr)
            n_cr = add_vertex(c_width / 2.0, profiles[i + 1][1], z_next)
            n_cl = add_vertex(-c_width / 2.0, profiles[i + 1][1], z_next)

            # Side decks
            add_quad(v_cr, curr[2], nxt[2], n_cr)
            add_quad(curr[3], v_cl, n_cl, nxt[3])

            # Cockpit floor
            f_y = -0.1
            f_cr = add_vertex(c_width / 2.0, f_y, z_curr)
            f_cl = add_vertex(-c_width / 2.0, f_y, z_curr)
            nf_cr = add_vertex(c_width / 2.0, f_y, z_next)
            nf_cl = add_vertex(-c_width / 2.0, f_y, z_next)

            # Cockpit inner walls
            add_quad(f_cr, v_cr, n_cr, nf_cr)
            add_quad(v_cl, f_cl, nf_cl, n_cl)

            # Cockpit floor surface
            add_quad(f_cl, f_cr, nf_cr, nf_cl)

            # Front and back cockpit bulkheads
            if z_curr == 2.0:
                add_quad(f_cl, v_cl, v_cr, f_cr)
            if z_next == -2.0:
                add_quad(n_cl, nf_cl, nf_cr, n_cr)

    # Windshield (solid thin prism so it is visible from both sides)
    w_base_r = add_vertex(1.0, 1.2, 1.5)
    w_base_l = add_vertex(-1.0, 1.2, 1.5)
    w_top_r = add_vertex(0.8, 2.2, 0.5)
    w_top_l = add_vertex(-0.8, 2.2, 0.5)
    add_extruded_quad(w_base_r, w_top_r, w_top_l, w_base_l, 0.0, 0.0, -0.08)

    # Seat backrest (solid thin prism)
    s_y = 0.2
    s_z = 0.0
    s_br = add_vertex(0.6, s_y, s_z)
    s_bl = add_vertex(-0.6, s_y, s_z)
    s_tr = add_vertex(0.6, s_y + 0.6, s_z - 0.5)
    s_tl = add_vertex(-0.6, s_y + 0.6, s_z - 0.5)
    add_extruded_quad(s_br, s_tr, s_tl, s_bl, 0.0, 0.0, -0.12)

    # Outboard motor (solid block)
    m_z = -4.5
    m_top_r = add_vertex(0.3, 1.5, m_z)
    m_top_l = add_vertex(-0.3, 1.5, m_z)
    m_bot_r = add_vertex(0.2, -0.8, m_z - 0.5)
    m_bot_l = add_vertex(-0.2, -0.8, m_z - 0.5)
    add_extruded_quad(m_top_l, m_top_r, m_bot_r, m_bot_l, 0.0, 0.0, -0.35)

    # Compute per-face normals so the mesh shades properly
    normals = []
    valid_faces = []
    for v1, v2, v3 in faces:
        p1 = vertices[v1 - 1]
        p2 = vertices[v2 - 1]
        p3 = vertices[v3 - 1]
        ux, uy, uz = p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2]
        vx, vy, vz = p3[0] - p1[0], p3[1] - p1[1], p3[2] - p1[2]
        nx = uy * vz - uz * vy
        ny = uz * vx - ux * vz
        nz = ux * vy - uy * vx
        length = math.sqrt(nx * nx + ny * ny + nz * nz)
        if length < 1e-8:
            # Skip degenerate triangles (e.g. collapsed bow tip)
            continue
        normals.append((nx / length, ny / length, nz / length))
        valid_faces.append((v1, v2, v3, len(normals)))

    with open("boat.obj", "w", encoding="utf-8") as f:
        for v in vertices:
            f.write(f"v {v[0]:.6g} {v[1]:.6g} {v[2]:.6g}\n")
        for n in normals:
            f.write(f"vn {n[0]:.6f} {n[1]:.6f} {n[2]:.6f}\n")
        for v1, v2, v3, ni in valid_faces:
            f.write(f"f {v1}//{ni} {v2}//{ni} {v3}//{ni}\n")


if __name__ == "__main__":
    generate_motor_boat()
