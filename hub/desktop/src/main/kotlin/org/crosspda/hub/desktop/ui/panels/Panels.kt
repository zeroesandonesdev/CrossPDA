package org.crosspda.hub.desktop.ui.panels

// Panels (design D4): each screen part (Agenda timeline, small months, side
// list, tables, note list, editors) is a composable here that takes its data
// and actions as parameters and reads its look only from the skin. A layout
// (ui/layouts) places panels; a panel never knows its neighbours. The screens
// move here as groups 3-8 rebuild them.
