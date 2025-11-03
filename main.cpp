#include <gtkmm.h>
#include <iostream>
#include <string>
#include <vector>

// -- NEW INCLUDES --
#include <thread>         // For std::thread
#include <mutex>          // For std::mutex (to protect shared data)
#include <glibmm/spawn.h> // For Glib::spawn_sync

// This is our custom Window class
class ClonerWindow : public Gtk::Window {
public:
    // Constructor that takes the Glade builder object
    ClonerWindow(BaseObjectType* cobject, const Glib::RefPtr<Gtk::Builder>& builder)
    : Gtk::Window(cobject) {

        // Get pointers to the widgets from the Glade file
        builder->get_widget("url_entry", m_url_entry);
        builder->get_widget("clone_button", m_clone_button);
        builder->get_widget("dir_chooser", m_dir_chooser);

        // --- Error handling for missing widgets ---
        if (!m_url_entry || !m_clone_button || !m_dir_chooser) {
            std::cerr << "Error: One or more widgets could not be found in Glade file." << std::endl;
            // You might want to throw an exception here
            return;
        }

        // --- Connect signals ---
        // 1. Connect the button's "clicked" signal
        m_clone_button->signal_clicked().connect(sigc::mem_fun(*this, &ClonerWindow::on_clone_button_clicked));

        // 2. Connect our thread dispatcher to its UI-thread handler
        // This is the key to thread-safe UI updates.
        m_dispatcher.connect(sigc::mem_fun(*this, &ClonerWindow::on_clone_finished));
    }

    ~ClonerWindow() override = default;

protected:
    // --- Signal Handlers ---

    // 1. (UI Thread) Called when the "Clone" button is clicked
    void on_clone_button_clicked() {
        std::string url = m_url_entry->get_text();
        std::string clone_dir = m_dir_chooser->get_filename();

        // --- Input Validation ---
        if (url.empty()) {
            show_error_dialog("URL entry is empty. Nothing to clone.");
            return;
        }
        if (clone_dir.empty()) {
            show_error_dialog("Target directory is not set. Please select a directory.");
            return;
        }

        // --- Disable UI to prevent double-clicks ---
        m_clone_button->set_sensitive(false);
        m_clone_button->set_label("Cloning...");
        m_url_entry->set_sensitive(false);
        m_dir_chooser->set_sensitive(false);

        // --- Launch the worker thread ---
        // We pass the URL and directory as arguments to the new thread's function.
        // We use [this] to capture the current object instance.
        std::thread worker_thread([this, url, clone_dir] {
            this->clone_in_worker_thread(url, clone_dir);
        });

        // Detach the thread. This lets it run independently.
        // The thread will notify us when it's done via the m_dispatcher.
        worker_thread.detach();
    }

    // 2. (Worker Thread) This runs in the background
    void clone_in_worker_thread(const std::string &url, const std::string& clone_dir) {
        std::string result_message;
        bool was_successful = false;

        try {
            // Use the absolute, FHS-standard path for git. This is the most reliable way.
            std::vector<std::string> argv = {"/usr/bin/git", "clone", url};

            std::string stdout_output, stderr_output;
            int exit_status;

            // This is the correct signature for spawn_sync without the environment
            Glib::spawn_sync(clone_dir, // The working directory
                             argv,      // The command and arguments
                             Glib::SPAWN_DEFAULT, // Flags
                             Glib::SlotSpawnChildSetup(), // Empty child setup slot
                             &stdout_output, // Capture stdout
                             &stderr_output, // Capture stderr
                             &exit_status);  // Get the exit code

            if (exit_status == 0) {
                result_message = "Clone successful!";
                was_successful = true;
            } else {
                // This is where we capture "already exists", "not found", etc.
                result_message = "Clone failed:\n" + stderr_output;
            }

        } catch (const Glib::SpawnError& ex) {
            // This catches errors like "git: command not found"
            // (Make sure to use std::string() for concatenation)
            result_message = std::string("SpawnError: Could not execute '/usr/bin/git'.\nIs git installed?\nDetails: ") + ex.what();
        } catch (const std::exception& ex) {
            // (Make sure to use std::string() for concatenation)
            result_message = std::string("An unexpected error occurred: ") + ex.what();
        }

        // --- Send the result back to the UI thread ---
        {
            std::lock_guard<std::mutex> lock(m_result_mutex);
            // Use the original member variable
            m_clone_result_message = result_message;
            m_clone_was_successful = was_successful;
        }

        // Emit the dispatcher signal.
        m_dispatcher.emit();
    }

    // 3. (UI Thread) Called by the dispatcher when the worker thread is done
    void on_clone_finished() {
        // --- Read the result (safely) ---
        std::string message;
        bool was_successful;
        {
            std::lock_guard<std::mutex> lock(m_result_mutex);
            message = m_clone_result_message;
            was_successful = m_clone_was_successful;
        }

        // --- Re-enable the UI ---
        m_clone_button->set_sensitive(true);
        m_clone_button->set_label("Clone");
        m_url_entry->set_sensitive(true);
        m_dir_chooser->set_sensitive(true);

        // --- Show the result dialog ---
        Gtk::MessageType msg_type = was_successful ? Gtk::MESSAGE_INFO : Gtk::MESSAGE_ERROR;
        Gtk::MessageDialog dialog(*this, "Clone Result", false, msg_type, Gtk::BUTTONS_OK, true);
        dialog.set_secondary_text(message);
        dialog.run();

        // Clear the URL entry box on success
        if (was_successful) {
            m_url_entry->set_text("");
        }
    }

    // --- Helper Utility ---
    void show_error_dialog(const std::string& message) {
        Gtk::MessageDialog dialog(*this, "Input Error", false, Gtk::MESSAGE_ERROR, Gtk::BUTTONS_OK, true);
        dialog.set_secondary_text(message);
        dialog.run();
    }

protected:
    // --- Member Variables ---

    // Widgets from Glade
    Gtk::Entry* m_url_entry = nullptr;
    Gtk::Button* m_clone_button = nullptr;
    Gtk::FileChooserButton* m_dir_chooser = nullptr;

    // Threading components
    Glib::Dispatcher m_dispatcher;      // Notifies UI thread
    std::string m_clone_result_message; // Shared data (the result)
    bool m_clone_was_successful = false; // Shared data (success state)
    std::mutex m_result_mutex;          // Protects shared data
};

// ===================================================================
// Main function (same as before, with correct error handling)
// ===================================================================
int main(int argc, char* argv[]) {
    auto app = Gtk::Application::create(argc, argv, "org.example.gitcloner");
    auto builder = Gtk::Builder::create();

    ClonerWindow* window = nullptr;

    try {
        builder->add_from_file("git_cloner.glade");
        builder->get_widget_derived("main_window", window);

        if (!window) {
            std::cerr << "Error: 'main_window' is null after loading." << std::endl;
            return 1;
        }

    } catch (const Gtk::BuilderError& ex) {
        std::cerr << "Gtk::BuilderError: " << ex.what() << std::endl;
        return 1;
    } catch (const Glib::FileError& ex) {
        std::cerr << "Glib::FileError (File not found?): " << ex.what() << std::endl;
        return 1;
    }

    return app->run(*window);
}