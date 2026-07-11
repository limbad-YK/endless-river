import math

def generate_motor_boat():
    vertices = []
    faces = []
    
    # Helper to add a vertex and return its 1-based index
    def add_vertex(x, y, z):
        vertices.append((x, y, z))
        return len(vertices)
        
    def add_quad(v1, v2, v3, v4):
        faces.append([v1, v2, v3])
        faces.append([v1, v3, v4])
        
    # We will build the boat with cross sections.
    # Length of boat = 10
    z_starts = [5, 4, 2, 0, -2, -4, -4.5]
    
    # For each z, we define a profile: [bottom_y, deck_y, bottom_width, deck_width]
    profiles = [
        [1.0,  1.5,  0.0,  0.0],   # Bow tip
        [0.2,  1.4,  0.5,  1.5],   # Bow curve
        [-0.3, 1.2,  1.5,  2.6],   # Mid bow
        [-0.4, 1.1,  1.8,  3.0],   # Mid boat
        [-0.4, 1.1,  1.8,  3.0],   # Aft
        [-0.3, 1.1,  1.7,  2.8],   # Stern
        [-0.3, 1.1,  1.7,  2.8],   # Transom (back flat)
    ]
    
    section_verts = []
    for i in range(len(z_starts)):
        z = z_starts[i]
        by, dy, bw, dw = profiles[i]
        
        # 5 points per section:
        # 0: center bottom (keel)
        # 1: right chine (bottom edge)
        # 2: right gunwale (deck edge)
        # 3: left gunwale (deck edge)
        # 4: left chine (bottom edge)
        
        v0 = add_vertex(0, by, z)
        v1 = add_vertex(bw/2, by + 0.1, z)
        v2 = add_vertex(dw/2, dy, z)
        v3 = add_vertex(-dw/2, dy, z)
        v4 = add_vertex(-bw/2, by + 0.1, z)
        
        section_verts.append([v0, v1, v2, v3, v4])
        
    # Connect sections
    for i in range(len(section_verts)-1):
        curr = section_verts[i]
        nxt = section_verts[i+1]
        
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
    faces.append([back[0], back[1], back[2]])
    faces.append([back[0], back[2], back[3]])
    faces.append([back[0], back[3], back[4]])
    
    # Close the deck
    # We leave a hole for the cockpit between z=2 and z=-2
    for i in range(len(section_verts)-1):
        curr = section_verts[i]
        nxt = section_verts[i+1]
        z_curr = z_starts[i]
        
        if z_curr > 2.0 or z_curr <= -4.0:
            # Solid deck
            add_quad(curr[3], curr[2], nxt[2], nxt[3])
        else:
            # Cockpit area: build side decks
            c_width = 1.8 # cockpit width
            v_cr = add_vertex(c_width/2, profiles[i][1], z_curr)
            v_cl = add_vertex(-c_width/2, profiles[i][1], z_curr)
            
            n_cr = add_vertex(c_width/2, profiles[i+1][1], z_starts[i+1])
            n_cl = add_vertex(-c_width/2, profiles[i+1][1], z_starts[i+1])
            
            # Right side deck
            add_quad(v_cr, curr[2], nxt[2], n_cr)
            # Left side deck
            add_quad(curr[3], v_cl, n_cl, nxt[3])
            
            # Floor of cockpit
            f_y = -0.1
            f_cr = add_vertex(c_width/2, f_y, z_curr)
            f_cl = add_vertex(-c_width/2, f_y, z_curr)
            nf_cr = add_vertex(c_width/2, f_y, z_starts[i+1])
            nf_cl = add_vertex(-c_width/2, f_y, z_starts[i+1])
            
            # Cockpit walls
            add_quad(f_cr, v_cr, n_cr, nf_cr)
            add_quad(v_cl, f_cl, nf_cl, n_cl)
            
            # Cockpit floor
            add_quad(f_cl, f_cr, nf_cr, nf_cl)
            
            # Front/back walls of cockpit
            if z_curr == 2:
                # front wall
                add_quad(f_cl, v_cl, curr[3], curr[2]) # not perfectly exact, let's just make a simple wall
                # Actually, simpler: 
                add_quad(f_cl, v_cl, v_cr, f_cr) # front wall
            
            if z_starts[i+1] == -4:
                # back wall
                add_quad(n_cl, nf_cl, nf_cr, n_cr)

    # Windshield
    w_base_r = add_vertex(1.0, 1.2, 1.5)
    w_base_l = add_vertex(-1.0, 1.2, 1.5)
    w_top_r = add_vertex(0.8, 2.2, 0.5)
    w_top_l = add_vertex(-0.8, 2.2, 0.5)
    
    add_quad(w_base_r, w_top_r, w_top_l, w_base_l)
    
    # Seats
    s_y = 0.2
    s_z = 0.0
    s_br = add_vertex(0.6, s_y, s_z)
    s_bl = add_vertex(-0.6, s_y, s_z)
    s_tr = add_vertex(0.6, s_y+0.6, s_z-0.5)
    s_tl = add_vertex(-0.6, s_y+0.6, s_z-0.5)
    add_quad(s_br, s_tr, s_tl, s_bl)
    
    # Outboard motor
    m_z = -4.5
    m_top_r = add_vertex(0.3, 1.5, m_z)
    m_top_l = add_vertex(-0.3, 1.5, m_z)
    m_bot_r = add_vertex(0.2, -0.8, m_z - 0.5)
    m_bot_l = add_vertex(-0.2, -0.8, m_z - 0.5)
    add_quad(m_top_l, m_top_r, m_bot_r, m_bot_l)
    
    with open('boat.obj', 'w') as f:
        for v in vertices:
            f.write(f"v {v[0]} {v[1]} {v[2]}\n")
            
        for face in faces:
            # OBJ faces can be 3 or 4 vertices
            if len(face) == 3:
                f.write(f"f {face[0]} {face[1]} {face[2]}\n")
            elif len(face) == 4:
                f.write(f"f {face[0]} {face[1]} {face[2]} {face[3]}\n")

generate_motor_boat()
