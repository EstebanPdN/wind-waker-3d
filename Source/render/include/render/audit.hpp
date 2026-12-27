#ifndef WW_RENDER_AUDIT_HPP
#define WW_RENDER_AUDIT_HPP

namespace render {
// Diagnostic runs only. Retain a separate CPU copy until the GPU releases the list.
bool auditLists();
// Hardware comparison with a smaller per-picture cache upload budget.
void paceVideoUploads();
bool buildingCommands();
}

#endif
